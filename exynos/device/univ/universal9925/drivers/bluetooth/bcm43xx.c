// SPDX-License-Identifier: GPL-2.0-only
/* Galaxy S22 Ultra Broadcom UART Bluetooth power and wake control. */
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of_gpio.h>
#include <linux/platform_device.h>
#include <linux/pm_wakeup.h>
#include <linux/rcupdate.h>
#include <linux/rfkill.h>
#include <linux/serial_core.h>
#include <linux/spinlock.h>
#include <linux/timer.h>
#include <soc/samsung/exynos-cpupm.h>

#define BCM43XX_UART 1
#define BCM43XX_IDLE_DELAY HZ

extern void (*s3c2410_serial_wake_peer[CONFIG_SERIAL_SAMSUNG_UARTS])(struct uart_port *);

struct bcm43xx {
	struct device *dev;
	struct rfkill *rfkill;
	struct wakeup_source *host_ws;
	struct wakeup_source *tx_ws;
	struct timer_list idle_timer;
	spinlock_t lock;
	int power_gpio;
	int tx_gpio;
	int host_gpio;
	int irq;
	int idle_index;
	bool powered;
};

static struct bcm43xx __rcu *bcm43xx_uart;

static void bcm43xx_idle(struct timer_list *timer)
{
	struct bcm43xx *bt = from_timer(bt, timer, idle_timer);
	unsigned long flags;

	spin_lock_irqsave(&bt->lock, flags);
	if (bt->powered && !timer_pending(timer)) {
		gpio_set_value(bt->tx_gpio, 0);
		__pm_relax(bt->tx_ws);
	}
	spin_unlock_irqrestore(&bt->lock, flags);
}

static void bcm43xx_wake_peer(struct uart_port *port)
{
	struct bcm43xx *bt;
	unsigned long flags;

	rcu_read_lock();
	bt = rcu_dereference(bcm43xx_uart);
	if (bt) {
		spin_lock_irqsave(&bt->lock, flags);
		if (bt->powered) {
			__pm_stay_awake(bt->tx_ws);
			gpio_set_value(bt->tx_gpio, 1);
			mod_timer(&bt->idle_timer, jiffies + BCM43XX_IDLE_DELAY);
		}
		spin_unlock_irqrestore(&bt->lock, flags);
	}
	rcu_read_unlock();
}

static irqreturn_t bcm43xx_host_wake(int irq, void *data)
{
	struct bcm43xx *bt = data;
	unsigned long flags;

	spin_lock_irqsave(&bt->lock, flags);
	if (bt->powered) {
		if (gpio_get_value(bt->host_gpio))
			__pm_stay_awake(bt->host_ws);
		else {
			__pm_relax(bt->host_ws);
			__pm_wakeup_event(bt->host_ws, 1000);
		}
	}
	spin_unlock_irqrestore(&bt->lock, flags);
	return IRQ_HANDLED;
}

static int bcm43xx_set_block(void *data, bool blocked)
{
	struct bcm43xx *bt = data;
	unsigned long flags;
	int ret;

	if (bt->powered == !blocked)
		return 0;

	if (!blocked) {
		ret = enable_irq_wake(bt->irq);
		if (ret)
			return ret;

		spin_lock_irqsave(&bt->lock, flags);
		bt->powered = true;
		spin_unlock_irqrestore(&bt->lock, flags);

		gpio_set_value_cansleep(bt->power_gpio, 1);
		exynos_update_ip_idle_status(bt->idle_index, 0);
		msleep(100);
		bcm43xx_host_wake(bt->irq, bt);
	} else {
		spin_lock_irqsave(&bt->lock, flags);
		bt->powered = false;
		gpio_set_value(bt->tx_gpio, 0);
		spin_unlock_irqrestore(&bt->lock, flags);

		del_timer_sync(&bt->idle_timer);
		gpio_set_value_cansleep(bt->power_gpio, 0);
		exynos_update_ip_idle_status(bt->idle_index, 1);
		disable_irq_wake(bt->irq);
		__pm_relax(bt->tx_ws);
		__pm_relax(bt->host_ws);
	}
	return 0;
}

static const struct rfkill_ops bcm43xx_rfkill_ops = {
	.set_block = bcm43xx_set_block,
};

static int bcm43xx_gpio(struct device *dev, unsigned int index,
			unsigned long flags, const char *label)
{
	int gpio = of_get_named_gpio(dev->of_node, "gpios", index);
	int ret;

	if (gpio < 0)
		return gpio;

	ret = devm_gpio_request_one(dev, gpio, flags, label);
	return ret ? ret : gpio;
}

static int bcm43xx_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct bcm43xx *bt;
	int ret;

	bt = devm_kzalloc(dev, sizeof(*bt), GFP_KERNEL);
	if (!bt)
		return -ENOMEM;

	bt->idle_index = exynos_get_idle_ip_index("bluetooth", 1);

	bt->dev = dev;
	bt->power_gpio = bcm43xx_gpio(dev, 0, GPIOF_OUT_INIT_LOW, "bt-enable");
	if (bt->power_gpio < 0)
		return dev_err_probe(dev, bt->power_gpio, "failed to get BT enable GPIO\n");

	bt->tx_gpio = bcm43xx_gpio(dev, 1, GPIOF_OUT_INIT_LOW, "bt-wake");
	if (bt->tx_gpio < 0)
		return dev_err_probe(dev, bt->tx_gpio, "failed to get BT wake GPIO\n");

	bt->host_gpio = bcm43xx_gpio(dev, 2, GPIOF_IN, "bt-host-wake");
	if (bt->host_gpio < 0)
		return dev_err_probe(dev, bt->host_gpio, "failed to get host wake GPIO\n");

	if (gpiod_cansleep(gpio_to_desc(bt->tx_gpio)) || gpiod_cansleep(gpio_to_desc(bt->host_gpio)))
		return dev_err_probe(dev, -EINVAL, "BT wake GPIOs must support atomic access\n");

	bt->irq = gpio_to_irq(bt->host_gpio);
	if (bt->irq < 0)
		return bt->irq;

	spin_lock_init(&bt->lock);
	timer_setup(&bt->idle_timer, bcm43xx_idle, 0);
	bt->host_ws = wakeup_source_register(dev, "BT_host_wake");
	bt->tx_ws = wakeup_source_register(dev, "BT_bt_wake");
	if (!bt->host_ws || !bt->tx_ws) {
		ret = -ENOMEM;
		goto unregister_wakeup;
	}

	ret = request_irq(bt->irq, bcm43xx_host_wake, IRQF_TRIGGER_RISING |
			  IRQF_TRIGGER_FALLING, "bt_host_wake", bt);
	if (ret)
		goto unregister_wakeup;

	bt->rfkill = rfkill_alloc("bcm43xx Bluetooth", dev, RFKILL_TYPE_BLUETOOTH,
				  &bcm43xx_rfkill_ops, bt);
	if (!bt->rfkill) {
		ret = -ENOMEM;
		goto free_irq;
	}

	if (cmpxchg(&s3c2410_serial_wake_peer[BCM43XX_UART],
		    NULL, bcm43xx_wake_peer)) {
		ret = -EBUSY;
		goto destroy_rfkill;
	}

	rcu_assign_pointer(bcm43xx_uart, bt);
	rfkill_init_sw_state(bt->rfkill, true);
	ret = rfkill_register(bt->rfkill);
	if (ret)
		goto clear_uart;

	platform_set_drvdata(pdev, bt);
	return 0;

clear_uart:
	WRITE_ONCE(s3c2410_serial_wake_peer[BCM43XX_UART], NULL);
	RCU_INIT_POINTER(bcm43xx_uart, NULL);
	synchronize_rcu();
destroy_rfkill:
	rfkill_destroy(bt->rfkill);
free_irq:
	free_irq(bt->irq, bt);
unregister_wakeup:
	wakeup_source_unregister(bt->tx_ws);
	wakeup_source_unregister(bt->host_ws);
	return ret;
}

static void bcm43xx_remove(struct platform_device *pdev)
{
	struct bcm43xx *bt = platform_get_drvdata(pdev);

	rfkill_unregister(bt->rfkill);
	WRITE_ONCE(s3c2410_serial_wake_peer[BCM43XX_UART], NULL);
	RCU_INIT_POINTER(bcm43xx_uart, NULL);
	synchronize_rcu();
	bcm43xx_set_block(bt, true);
	free_irq(bt->irq, bt);
	rfkill_destroy(bt->rfkill);
	wakeup_source_unregister(bt->tx_ws);
	wakeup_source_unregister(bt->host_ws);
}

static const struct of_device_id bcm43xx_of_match[] = {
	{ .compatible = "samsung,bcm43xx" },
	{ }
};
MODULE_DEVICE_TABLE(of, bcm43xx_of_match);

static struct platform_driver bcm43xx_driver = {
	.probe = bcm43xx_probe,
	.remove_new = bcm43xx_remove,
	.driver = {
		.name = "bcm43xx",
		.of_match_table = bcm43xx_of_match,
	},
};
module_platform_driver(bcm43xx_driver);

MODULE_DESCRIPTION("Broadcom UART Bluetooth power control for Galaxy S22 Ultra");
MODULE_LICENSE("GPL");
