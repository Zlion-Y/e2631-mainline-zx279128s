// SPDX-License-Identifier: GPL-2.0-only
/*
 * Clean-room on-die thermal sensor driver for ZTE ZX279128S
 *
 * Uses the crm2 syscon regmap (offsets 0x34..0x3c) without overlapping the
 * CRM2 clock/reset controller range.
 */

#include <linux/bits.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/iopoll.h>
#include <linux/math64.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/thermal.h>

#include "thermal_hwmon.h"

#define ZX_TEMP_CFG		0x34
#define  ZX_TEMP_CFG_PD		BIT(12)
#define  ZX_TEMP_CFG_EN		BIT(13)
#define  ZX_TEMP_CFG_SEL_MASK	GENMASK(17, 16)
#define ZX_TEMP_DOUT		0x38
#define  ZX_TEMP_DOUT_READY	BIT(12)
#define  ZX_TEMP_DOUT_MASK	GENMASK(9, 0)
#define ZX_TEMP_INT_MASK	0x3c

#define ZX_TEMP_POLL_US		100
#define ZX_TEMP_TIMEOUT_US	20000
#define ZX_TEMP_TARGET_SAMPLES	10
#define ZX_TEMP_MAX_ATTEMPTS	64

struct zx_thermal_data {
	struct device *dev;
	struct regmap *regmap;
	struct mutex lock;
};

static int zx_thermal_sample(struct zx_thermal_data *data, int *temp_mc)
{
	u32 val = 0, sum = 0;
	int samples = 0;
	int attempt, ret;
	s64 avg;

	ret = regmap_read_poll_timeout(data->regmap, ZX_TEMP_DOUT, val,
				       val & ZX_TEMP_DOUT_READY,
				       ZX_TEMP_POLL_US, ZX_TEMP_TIMEOUT_US);
	if (ret)
		return ret;

	for (attempt = 0; attempt < ZX_TEMP_MAX_ATTEMPTS && samples < ZX_TEMP_TARGET_SAMPLES; attempt++) {
		ret = regmap_update_bits(data->regmap, ZX_TEMP_CFG, ZX_TEMP_CFG_EN, 0);
		if (ret)
			return ret;
		udelay(100);

		ret = regmap_update_bits(data->regmap, ZX_TEMP_CFG, ZX_TEMP_CFG_PD, ZX_TEMP_CFG_PD);
		if (ret)
			return ret;
		udelay(100);

		ret = regmap_update_bits(data->regmap, ZX_TEMP_CFG, ZX_TEMP_CFG_PD, 0);
		if (ret)
			return ret;
		udelay(100);

		ret = regmap_update_bits(data->regmap, ZX_TEMP_CFG, ZX_TEMP_CFG_EN, ZX_TEMP_CFG_EN);
		if (ret)
			return ret;
		udelay(100);

		ret = regmap_read(data->regmap, ZX_TEMP_DOUT, &val);
		if (ret)
			return ret;
		val &= ZX_TEMP_DOUT_MASK;
		if (val) {
			sum += val;
			samples++;
		}
	}

	if (!samples)
		return -ETIMEDOUT;

	avg = (s64)sum;
	*temp_mc = (int)(div_s64(div_s64(avg, samples) * 1550000LL, 1024) - 1104000LL);
	return 0;
}

static int zx_thermal_get_temp(struct thermal_zone_device *tz, int *temp)
{
	struct zx_thermal_data *data = thermal_zone_device_priv(tz);
	int ret;

	mutex_lock(&data->lock);
	ret = zx_thermal_sample(data, temp);
	mutex_unlock(&data->lock);
	return ret;
}

static const struct thermal_zone_device_ops zx_thermal_ops = {
	.get_temp = zx_thermal_get_temp,
};

static int zx_thermal_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct thermal_zone_device *tz;
	struct zx_thermal_data *data;
	u32 val = 0;
	int temp = 0, ret;

	data = devm_kzalloc(dev, sizeof(*data), GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	data->dev = dev;
	mutex_init(&data->lock);
	data->regmap = syscon_regmap_lookup_by_phandle(dev->of_node, "zte,crm2");
	if (IS_ERR(data->regmap))
		return dev_err_probe(dev, PTR_ERR(data->regmap), "failed to get crm2 syscon\n");

	ret = regmap_update_bits(data->regmap, ZX_TEMP_CFG, ZX_TEMP_CFG_PD, 0);
	if (ret)
		return ret;
	usleep_range(100, 150);

	ret = regmap_update_bits(data->regmap, ZX_TEMP_CFG,
				 ZX_TEMP_CFG_EN | ZX_TEMP_CFG_SEL_MASK, ZX_TEMP_CFG_EN);
	if (ret)
		return ret;

	ret = regmap_write(data->regmap, ZX_TEMP_INT_MASK, 0x3fffffff);
	if (ret)
		return ret;

	ret = regmap_read_poll_timeout(data->regmap, ZX_TEMP_DOUT, val,
				       val & ZX_TEMP_DOUT_MASK,
				       ZX_TEMP_POLL_US, ZX_TEMP_TIMEOUT_US);
	if (ret)
		dev_warn(dev, "initial thermal sample timeout (%d)\n", ret);

	tz = devm_thermal_of_zone_register(dev, 0, data, &zx_thermal_ops);
	if (IS_ERR(tz))
		return dev_err_probe(dev, PTR_ERR(tz), "failed to register thermal zone\n");

	ret = devm_thermal_add_hwmon_sysfs(dev, tz);
	if (ret)
		dev_warn(dev, "failed to add hwmon sysfs (%d)\n", ret);

	mutex_lock(&data->lock);
	ret = zx_thermal_sample(data, &temp);
	mutex_unlock(&data->lock);
	if (ret)
		dev_warn(dev, "initial thermal reading failed (%d)\n", ret);
	else
		dev_info(dev, "ZX279128S thermal sensor ready (%d mC)\n", temp);

	return 0;
}

static const struct of_device_id zx_thermal_of_match[] = {
	{ .compatible = "zte,zx279128s-thermal" },
	{ }
};
MODULE_DEVICE_TABLE(of, zx_thermal_of_match);

static struct platform_driver zx_thermal_driver = {
	.probe = zx_thermal_probe,
	.driver = {
		.name = "zx279128s-thermal",
		.of_match_table = zx_thermal_of_match,
	},
};
module_platform_driver(zx_thermal_driver);

MODULE_DESCRIPTION("Clean-room ZX279128S SoC Thermal Sensor Driver");
MODULE_LICENSE("GPL");
