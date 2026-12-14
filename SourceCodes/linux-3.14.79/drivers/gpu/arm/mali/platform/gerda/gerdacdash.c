#include <linux/platform_device.h>
#include <linux/mali/mali_utgard.h>
#include "mali_kernel_common.h"

int mali_platform_init(struct platform_device *device);
int mali_platform_deinit(void);
int mali_platform_device_init(struct platform_device *device);
int mali_platform_device_deinit(struct platform_device *device);

/* Software configuration */
static struct mali_gpu_device_data mali_gpu_data = {
	.fb_start = 0x82600000,
	.fb_size  = 0x2EE000,    /* 800 * 480 * 4 * 2 */
	.control_interval = 500, /* 500ms */
};

static struct device_type mali_gpu_device_device_type = {
};

int mali_platform_init(struct platform_device *device)
{
	return 0;
}

int mali_platform_deinit()
{
	return 0;
}

int mali_platform_device_init(struct platform_device *device)
{
	int err = -1;
	
	/* Add platform related data. */
	err = platform_device_add_data(device, &mali_gpu_data, sizeof(mali_gpu_data));
	device->dev.type = &mali_gpu_device_device_type; /* support power management. */
	
	/* Platform related component initialize, include clocks get and enable,
	regulator get and enable.*/
	if (0 == err) {
		mali_platform_init(device);
		
		#ifdef CONFIG_PM_RUNTIME
		/* runtime enable */
		pm_runtime_set_autosuspend_delay(&(device->dev), 1000);
		pm_runtime_use_autosuspend(&(device->dev));
		pm_runtime_enable(&(device->dev));
		#endif
		
		return 0;
	}
	return err;
}

int mali_platform_device_deinit(struct platform_device *device)
{
	MALI_IGNORE(device);
	return mali_platform_deinit();
}
