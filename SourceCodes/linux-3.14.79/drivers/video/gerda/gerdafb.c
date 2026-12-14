/*
 * Simplest possible simple frame-buffer driver, as a platform device
 *
 * Copyright (c) 2013, Stephen Warren
 *
 * Based on q40fb.c, which was:
 * Copyright (C) 2001 Richard Zidlicky <rz@linux-m68k.org>
 *
 * Also based on offb.c, which was:
 * Copyright (C) 1997 Geert Uytterhoeven
 * Copyright (C) 1996 Paul Mackerras
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 *
 * ChangeLog
 * 2017-2018 Panasonic Semiconductor Solutions Co., Ltd.
 *      - Modefy for our hardware
 */

#include <linux/errno.h>
#include <linux/fb.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include "gerdafb.h"

static struct fb_fix_screeninfo gerdafb_fix = {
	.id		= "gerda",
	.type		= FB_TYPE_PACKED_PIXELS,
	.visual		= FB_VISUAL_TRUECOLOR,
	.accel		= FB_ACCEL_NONE,
	.ypanstep	= 1,
};

static struct fb_var_screeninfo gerdafb_var = {
	.height		= -1,
	.width		= -1,
	.activate	= FB_ACTIVATE_NOW,
	.vmode		= FB_VMODE_NONINTERLACED,
};

static int gerdafb_setcolreg(u_int regno, u_int red, u_int green, u_int blue,
			      u_int transp, struct fb_info *info)
{
	u32 *pal = info->pseudo_palette;
	u32 cr = red >> (16 - info->var.red.length);
	u32 cg = green >> (16 - info->var.green.length);
	u32 cb = blue >> (16 - info->var.blue.length);
	u32 value;

	if (regno >= 16)
		return -EINVAL;

	value = (cr << info->var.red.offset) |
		(cg << info->var.green.offset) |
		(cb << info->var.blue.offset);
	if (info->var.transp.length > 0) {
		u32 mask = (1 << info->var.transp.length) - 1;
		mask <<= info->var.transp.offset;
		value |= mask;
	}
	pal[regno] = value;

	return 0;
}

static void gerdafb_destroy(struct fb_info *info)
{
	if (info->screen_base)
		iounmap(info->screen_base);
}

static int gerdafb_pan_display(struct fb_var_screeninfo *var, struct fb_info *info)
{
	return 0;
}

static struct fb_ops gerdafb_ops = {
	.owner		= THIS_MODULE,
	.fb_destroy	= gerdafb_destroy,
	.fb_setcolreg	= gerdafb_setcolreg,
	.fb_fillrect	= cfb_fillrect,
	.fb_copyarea	= cfb_copyarea,
	.fb_imageblit	= cfb_imageblit,
	.fb_pan_display	= gerdafb_pan_display,
};

static struct gerdafb_format gerdafb_formats[] = GERDAFB_FORMATS;

struct gerdafb_params {
	u32 width;
	u32 height;
	u32 stride;
	struct gerdafb_format *format;
};

static int gerdafb_parse_dt(struct platform_device *pdev,
			   struct gerdafb_params *params)
{
	struct device_node *np = pdev->dev.of_node;
	int ret;
	const char *format;
	int i;

	ret = of_property_read_u32(np, "width", &params->width);
	if (ret) {
		dev_err(&pdev->dev, "Can't parse width property\n");
		return ret;
	}

	ret = of_property_read_u32(np, "height", &params->height);
	if (ret) {
		dev_err(&pdev->dev, "Can't parse height property\n");
		return ret;
	}

	ret = of_property_read_u32(np, "stride", &params->stride);
	if (ret) {
		dev_err(&pdev->dev, "Can't parse stride property\n");
		return ret;
	}

	ret = of_property_read_string(np, "format", &format);
	if (ret) {
		dev_err(&pdev->dev, "Can't parse format property\n");
		return ret;
	}
	params->format = NULL;
	for (i = 0; i < ARRAY_SIZE(gerdafb_formats); i++) {
		if (strcmp(format, gerdafb_formats[i].name))
			continue;
		params->format = &gerdafb_formats[i];
		break;
	}
	if (!params->format) {
		dev_err(&pdev->dev, "Invalid format value\n");
		return -EINVAL;
	}

	return 0;
}

static int gerdafb_parse_pd(struct platform_device *pdev,
			     struct gerdafb_params *params)
{
	struct gerdafb_platform_data *pd = dev_get_platdata(&pdev->dev);
	int i;

	params->width = pd->width;
	params->height = pd->height;
	params->stride = pd->stride;

	params->format = NULL;
	for (i = 0; i < ARRAY_SIZE(gerdafb_formats); i++) {
		if (strcmp(pd->format, gerdafb_formats[i].name))
			continue;

		params->format = &gerdafb_formats[i];
		break;
	}

	if (!params->format) {
		dev_err(&pdev->dev, "Invalid format value\n");
		return -EINVAL;
	}

	return 0;
}

static int gerdafb_probe(struct platform_device *pdev)
{
	int ret;
	struct gerdafb_params params;
	struct fb_info *info;
	struct resource *mem;
	u32 num_buffers = 0;

	if (fb_get_options("gerdafb", NULL))
		return -ENODEV;

	ret = -ENODEV;
	if (dev_get_platdata(&pdev->dev))
		ret = gerdafb_parse_pd(pdev, &params);
	else if (pdev->dev.of_node)
		ret = gerdafb_parse_dt(pdev, &params);

	if (ret)
		return ret;

	mem = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!mem) {
		dev_err(&pdev->dev, "No memory resource\n");
		return -EINVAL;
	}

	info = framebuffer_alloc(sizeof(u32) * 16, &pdev->dev);
	if (!info)
		return -ENOMEM;
	platform_set_drvdata(pdev, info);

	info->fix = gerdafb_fix;
	info->fix.smem_start = mem->start;
	info->fix.smem_len = resource_size(mem);
	info->fix.line_length = params.stride;

	info->var = gerdafb_var;
	info->var.xres = params.width;
	info->var.yres = params.height;
	info->var.xres_virtual = params.width;
	num_buffers = info->fix.smem_len / info->fix.line_length / info->var.yres;
	info->var.yres_virtual = info->var.yres * num_buffers;
	info->var.bits_per_pixel = params.format->bits_per_pixel;
	info->var.red = params.format->red;
	info->var.green = params.format->green;
	info->var.blue = params.format->blue;
	info->var.transp = params.format->transp;

	info->apertures = alloc_apertures(1);
	if (!info->apertures) {
		framebuffer_release(info);
		return -ENOMEM;
	}
	info->apertures->ranges[0].base = info->fix.smem_start;
	info->apertures->ranges[0].size = info->fix.smem_len;

	info->fbops = &gerdafb_ops;
	info->flags = FBINFO_DEFAULT | FBINFO_MISC_FIRMWARE;
	info->screen_base = ioremap_wc(info->fix.smem_start,
				       info->fix.smem_len);
	if (!info->screen_base) {
		framebuffer_release(info);
		return -ENODEV;
	}
	info->pseudo_palette = (void *)(info + 1);

	dev_info(&pdev->dev, "framebuffer at 0x%lx, 0x%x bytes, mapped to 0x%p\n",
			     info->fix.smem_start, info->fix.smem_len,
			     info->screen_base);
	dev_info(&pdev->dev, "format=%s, mode=%dx%dx%d, linelength=%d\n",
			     params.format->name,
			     info->var.xres, info->var.yres,
			     info->var.bits_per_pixel, info->fix.line_length);

	ret = register_framebuffer(info);
	if (ret < 0) {
		dev_err(&pdev->dev, "Unable to register gerdafb: %d\n", ret);
		iounmap(info->screen_base);
		framebuffer_release(info);
		return ret;
	}

	dev_info(&pdev->dev, "fb%d: gerdafb registered!\n", info->node);

	return 0;
}

static int gerdafb_remove(struct platform_device *pdev)
{
	struct fb_info *info = platform_get_drvdata(pdev);

	unregister_framebuffer(info);
	framebuffer_release(info);

	return 0;
}

static const struct of_device_id gerdafb_of_match[] = {
	{ .compatible = "gerda-framebuffer", },
	{ },
};
MODULE_DEVICE_TABLE(of, gerdafb_of_match);

static struct platform_driver gerdafb_driver = {
	.driver = {
		.name = "gerda-framebuffer",
		.owner = THIS_MODULE,
		.of_match_table = gerdafb_of_match,
	},
	.probe = gerdafb_probe,
	.remove = gerdafb_remove,
};
module_platform_driver(gerdafb_driver);

MODULE_AUTHOR("Panasonic Semiconductor Solutions Co., Ltd.");
MODULE_DESCRIPTION("Gerda framebuffer driver");
MODULE_LICENSE("GPL v2");
