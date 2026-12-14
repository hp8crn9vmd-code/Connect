#include <linux/pm.h>
#include <linux/acpi.h>

struct usb_hub_descriptor;
struct dev_state;

/* Functions local to drivers/usb/core/ */

extern int usb_create_sysfs_dev_files(struct usb_device *dev);
extern void usb_remove_sysfs_dev_files(struct usb_device *dev);
extern void usb_create_sysfs_intf_files(struct usb_interface *intf);
extern void usb_remove_sysfs_intf_files(struct usb_interface *intf);
extern int usb_create_ep_devs(struct device *parent,
				struct usb_host_endpoint *endpoint,
				struct usb_device *udev);
extern void usb_remove_ep_devs(struct usb_host_endpoint *endpoint);

extern void usb_enable_endpoint(struct usb_device *dev,
		struct usb_host_endpoint *ep, bool reset_toggle);
extern void usb_enable_interface(struct usb_device *dev,
		struct usb_interface *intf, bool reset_toggles);
extern void usb_disable_endpoint(struct usb_device *dev, unsigned int epaddr,
		bool reset_hardware);
extern void usb_disable_interface(struct usb_device *dev,
		struct usb_interface *intf, bool reset_hardware);
extern void usb_release_interface_cache(struct kref *ref);
extern void usb_disable_device(struct usb_device *dev, int skip_ep0);
extern int usb_deauthorize_device(struct usb_device *);
extern int usb_authorize_device(struct usb_device *);
extern void usb_detect_quirks(struct usb_device *udev);
extern void usb_detect_interface_quirks(struct usb_device *udev);
extern int usb_remove_device(struct usb_device *udev);

extern int usb_get_device_descriptor(struct usb_device *dev,
		unsigned int size);
extern int usb_get_bos_descriptor(struct usb_device *dev);
extern void usb_release_bos_descriptor(struct usb_device *dev);
extern char *usb_cache_string(struct usb_device *udev, int index);
extern int usb_set_configuration(struct usb_device *dev, int configuration);
extern int usb_choose_configuration(struct usb_device *udev);

static inline unsigned usb_get_max_power(struct usb_device *udev,
		struct usb_host_config *c)
{
	/* SuperSpeed power is in 8 mA units; others are in 2 mA units */
	unsigned mul = (udev->speed >= USB_SPEED_SUPER ? 8 : 2);

	return c->desc.bMaxPower * mul;
}

extern void usb_kick_khubd(struct usb_device *dev);
extern int usb_match_one_id_intf(struct usb_device *dev,
				 struct usb_host_interface *intf,
				 const struct usb_device_id *id);
extern int usb_match_device(struct usb_device *dev,
			    const struct usb_device_id *id);
extern void usb_forced_unbind_intf(struct usb_interface *intf);
extern void usb_unbind_and_rebind_marked_interfaces(struct usb_device *udev);

extern int usb_hub_claim_port(struct usb_device *hdev, unsigned port,
		struct dev_state *owner);
extern int usb_hub_release_port(struct usb_device *hdev, unsigned port,
		struct dev_state *owner);
extern void usb_hub_release_all_ports(struct usb_device *hdev,
		struct dev_state *owner);
extern bool usb_device_is_owned(struct usb_device *udev);

extern int  usb_hub_init(void);
extern void usb_hub_cleanup(void);
extern int usb_major_init(void);
extern void usb_major_cleanup(void);

#ifdef	CONFIG_PM

extern int usb_suspend(struct device *dev, pm_message_t msg);
extern int usb_resume(struct device *dev, pm_message_t msg);
extern int usb_resume_complete(struct device *dev);

extern int usb_port_suspend(struct usb_device *dev, pm_message_t msg);
extern int usb_port_resume(struct usb_device *dev, pm_message_t msg);

#else

static inline int usb_port_suspend(struct usb_device *udev, pm_message_t msg)
{
	return 0;
}

static inline int usb_port_resume(struct usb_device *udev, pm_message_t msg)
{
	return 0;
}

#endif

#ifdef CONFIG_PM_RUNTIME

extern void usb_autosuspend_device(struct usb_device *udev);
extern int usb_autoresume_device(struct usb_device *udev);
extern int usb_remote_wakeup(struct usb_device *dev);
extern int usb_runtime_suspend(struct device *dev);
extern int usb_runtime_resume(struct device *dev);
extern int usb_runtime_idle(struct device *dev);
extern int usb_set_usb2_hardware_lpm(struct usb_device *udev, int enable);

#else

#define usb_autosuspend_device(udev)		do {} while (0)
static inline int usb_autoresume_device(struct usb_device *udev)
{
	return 0;
}

static inline int usb_remote_wakeup(struct usb_device *udev)
{
	return 0;
}

static inline int usb_set_usb2_hardware_lpm(struct usb_device *udev, int enable)
{
	return 0;
}
#endif

extern struct bus_type usb_bus_type;
extern struct device_type usb_device_type;
extern struct device_type usb_if_device_type;
extern struct device_type usb_ep_device_type;
extern struct device_type usb_port_device_type;
extern struct usb_device_driver usb_generic_driver;

static inline int is_usb_device(const struct device *dev)
{
	return dev->type == &usb_device_type;
}

static inline int is_usb_interface(const struct device *dev)
{
	return dev->type == &usb_if_device_type;
}

static inline int is_usb_endpoint(const struct device *dev)
{
	return dev->type == &usb_ep_device_type;
}

static inline int is_usb_port(const struct device *dev)
{
	return dev->type == &usb_port_device_type;
}

/* Do the same for device drivers and interface drivers. */

static inline int is_usb_device_driver(struct device_driver *drv)
{
	return container_of(drv, struct usbdrv_wrap, driver)->
			for_devices;
}

/* for labeling diagnostics */
extern const char *usbcore_name;

/* sysfs stuff */
extern const struct attribute_group *usb_device_groups[];
extern const struct attribute_group *usb_interface_groups[];

/* usbfs stuff */
extern struct mutex usbfs_mutex;
extern struct usb_driver usbfs_driver;
extern const struct file_operations usbfs_devices_fops;
extern const struct file_operations usbdev_file_operations;
extern void usbfs_conn_disc_event(void);

extern int usb_devio_init(void);
extern void usb_devio_cleanup(void);

/* internal notify stuff */
extern void usb_notify_add_device(struct usb_device *udev);
extern void usb_notify_remove_device(struct usb_device *udev);
extern void usb_notify_add_bus(struct usb_bus *ubus);
extern void usb_notify_remove_bus(struct usb_bus *ubus);
extern enum usb_port_connect_type
	usb_get_hub_port_connect_type(struct usb_device *hdev, int port1);
extern void usb_set_hub_port_connect_type(struct usb_device *hdev, int port1,
	enum usb_port_connect_type type);
extern void usb_hub_adjust_deviceremovable(struct usb_device *hdev,
		struct usb_hub_descriptor *desc);

#ifdef CONFIG_ACPI
extern int usb_acpi_register(void);
extern void usb_acpi_unregister(void);
extern acpi_handle usb_get_hub_port_acpi_handle(struct usb_device *hdev,
	int port1);
#else
static inline int usb_acpi_register(void) { return 0; };
static inline void usb_acpi_unregister(void) { };
#endif

#if defined(CONFIG_USB_PANASONIC_OC_DETECT)		/*_ GerdaC 2015/1/5 _*/
void usb_initialize_oc( struct usb_device *udev );						/*_ デバイスのオーバーカレントに関するリソースを初期化する _*/
void usb_finish_oc( struct usb_device *udev );							/*_ デバイスからオーバーカレントに関するリソースを開放する _*/
void usb_notify_oc( struct usb_device *udev, int port, u32 status );	/*_ オーバーカレントの発生を通知する _*/
extern const struct attribute_group dev_oc_ind_attr_grp;				/*_ sysfsにoc_indを登録する為のエントリ _*/
#endif

#if defined(CONFIG_USB_PANASONIC_PORT_CONTROL)	/*_ GerdaC 2015/1/5 _*/
int usb_get_hub_status(struct usb_device* udev_ptr, u32 *data);
int usb_get_port_status(struct usb_device* udev_ptr, u32 index, u32* status_ptr);
int usb_set_port_status(struct usb_device* udev_ptr, u32 index, u32 status);
int usb_clr_port_status(struct usb_device* udev_ptr, u32 index, u32 status);
int usb_set_port_reset(struct usb_device* udev_ptr);
int usb_set_port_oc(struct usb_device* udev_ptr, u32 ignore);
extern const struct attribute_group dev_port_attr_grp;					/*_ sysfsにport_ctrl,port_statusを登録する為のエントリ _*/
#endif

#if CONFIG_USB_PANASONIC_HOST_RELATIVE_ADDRESS
#include <linux/dmapool.h>
#include <linux/dma-mapping.h>

/* Absolute address to Relative address */
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USB_DDR_BASE_ADDR (0x80000000)
#else
#define USB_DDR_BASE_ADDR (0xA0000000)
#endif
static inline void *usb_dma_pool_alloc(struct dma_pool *pool, gfp_t mem_flags,dma_addr_t *handle)
{
	void *retval;
	retval = dma_pool_alloc(pool, mem_flags, handle);
	*handle -= USB_DDR_BASE_ADDR;

	return retval;
}

static inline void usb_dma_pool_free(struct dma_pool *pool, void *vaddr, dma_addr_t addr)
{
	dma_pool_free(pool, vaddr, addr + USB_DDR_BASE_ADDR);
}

static inline dma_addr_t usb_dma_map_single(struct device *dev, void *ptr, size_t size, enum dma_data_direction direction)
{
	return ( dma_map_single(dev, ptr, size, direction) - USB_DDR_BASE_ADDR );
}

static inline void usb_dma_unmap_single(struct device *dev, dma_addr_t dma_addr, size_t size, enum dma_data_direction direction)
{
	dma_unmap_single(dev, dma_addr + USB_DDR_BASE_ADDR, size, direction);
}


static void * usb_dma_alloc_coherent(struct device *dev, size_t size, dma_addr_t *dma_handle, gfp_t flag)
{
	void *retval;
	retval = dma_alloc_coherent(dev, size, dma_handle, flag);
	*dma_handle -= USB_DDR_BASE_ADDR;

	return retval;

}

static inline void usb_dma_free_coherent(struct device *dev, size_t size, void *kvaddr,dma_addr_t dma_handle)
{
	dma_free_coherent(dev, size, kvaddr, dma_handle + USB_DDR_BASE_ADDR);
}

static inline dma_addr_t usb_dma_map_page(struct device *dev, struct page *page, size_t offset, size_t size, enum dma_data_direction dir)
{
	return ( dma_map_page(dev, page, offset, size, dir) - USB_DDR_BASE_ADDR );
}

static inline void usb_dma_unmap_page(struct device *dev, dma_addr_t addr, size_t size, enum dma_data_direction dir)
{
	dma_unmap_page(dev, addr + USB_DDR_BASE_ADDR, size, dir);
}







#endif
