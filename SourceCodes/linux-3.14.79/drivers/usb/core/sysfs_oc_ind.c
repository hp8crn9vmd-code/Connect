/*
 * Copyright (C) 2010, Panasonic Corporation.
 *                       All Rights Reserved.
 *
 */

#if defined(CONFIG_USB_PANASONIC_OC_DETECT)

#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/slab.h>
#include <linux/usb.h>
#include <linux/usb/quirks.h>
#include "usb.h"

#define assert(s) do{if (!(s)) panic(#s);} while(0);

/*_ デバイスのオーバーカレントに関するリソースを初期化する _*/
void usb_initialize_oc( struct usb_device *udev )
{
	spin_lock_init( &udev->oc_ind_lock );
}

/*_ デバイスからオーバーカレントに関するリソースを開放する _*/
void usb_finish_oc( struct usb_device *udev )
{
	struct st_oc_ind	*oc_ind, *next;
	unsigned long		flags;
	
	spin_lock_irqsave( &udev->oc_ind_lock, flags );
	{
		for( oc_ind = udev->oc_ind ; oc_ind ; oc_ind = next ){
			next = oc_ind->next;
			kfree( oc_ind );
		}
		udev->oc_ind = NULL;
	}
	spin_unlock_irqrestore( &udev->oc_ind_lock, flags );
}

/*_ 新しいoc_indを作成する。既にリストに登録されている場合は、NULLを返す _*/
static struct st_oc_ind* create_new_oc_ind( struct usb_device* udev, int port, const char* msg )
{
	struct st_oc_ind	*oc_ind;
	
	oc_ind = udev->oc_ind;
	
	/*_ @LINUXHOST:V0302nx[11/11/11] メモリ確保用フラグ変更 _*/
	/*_  sleep禁止コンテキストから呼び出されるため _*/

	if( oc_ind == NULL )
		return udev->oc_ind = kzalloc( sizeof(struct st_oc_ind), GFP_ATOMIC );	/*_ リストは空。先頭にoc_indを作る _*/
	
	/*_ リストを辿り最後のノードを探す。登録済みである事が判明すれば処理を止める _*/
	for( ; ; oc_ind = oc_ind->next ){
		if( oc_ind->port == port && strcmp(oc_ind->msg,msg) == 0 )	/*_ statusもチェックする必要があるのか要検討 _*/
			return NULL;					/*_ 既に登録済み _*/
		if( oc_ind->next == NULL ) break;	/*_ 今回のoc_indが最後尾 _*/
	}
	
	return oc_ind->next = kzalloc( sizeof(struct st_oc_ind), GFP_ATOMIC );	/*_ リストの最後尾にoc_indを作る _*/
}

/*_ オーバーカレントの発生を通知する _*/
void usb_notify_oc( struct usb_device *udev, int port, u32 status )
{
	struct st_oc_ind	*oc_ind;
	unsigned long		flags;
	const char			*msg;
	
	if( !udev ) return;
	
	msg = udev->dev.kobj.name;
	assert( msg != NULL );
	while( udev->parent != NULL ) udev = udev->parent;	/*_ ルートハブのudevを探す _*/
	
/*_ 	printk( "notify_oc %s : %d\n", msg, port ); _*/
	
	spin_lock_irqsave( &udev->oc_ind_lock, flags );
	{
		oc_ind = create_new_oc_ind( udev, port, msg );
		if( oc_ind ){
			oc_ind->port = port;
			oc_ind->status = status;
			assert( strlen(msg) < sizeof(oc_ind->msg) );
			sprintf( oc_ind->msg, "%s", msg );
		}
	}
	spin_unlock_irqrestore( &udev->oc_ind_lock, flags );
}

/*_ sysfsのoc_indを読み込んだ際に文字列を組み立てる関数。 _*/
/*_ オーバーカレントの発生をユーザに通知する。読むと、読んだデータはリストから消えるので注意。 _*/
static ssize_t show_oc_ind(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct usb_device	*udev;
	struct st_oc_ind	*oc_ind;
	unsigned long		flags;
	ssize_t				sz;
	
	udev = to_usb_device(dev);
	
	if( likely(!udev->oc_ind) ) return 0;	/*_ 排他制御をする前に事前チェック。オーバーカレントは発生していない事の方が多い。 _*/
	
	spin_lock_irqsave( &udev->oc_ind_lock, flags );
	{
		oc_ind = udev->oc_ind;				/*_ 先頭のoc_indを抜き取る _*/
		if( likely(oc_ind) )
			udev->oc_ind = oc_ind->next;	/*_ ２番目のoc_indを先頭に持ってくる _*/
	}
	spin_unlock_irqrestore( &udev->oc_ind_lock, flags );
	
	if( unlikely(!oc_ind) ) return 0;
	
	sz = sprintf( buf, "%s %d %08x\n", oc_ind->msg, oc_ind->port, oc_ind->status );
	kfree( oc_ind );
	
	return sz;
}
static DEVICE_ATTR(oc_ind, S_IRUGO, show_oc_ind, NULL);

static struct attribute *dev_oc_ind_attrs[] = {
	&dev_attr_oc_ind.attr,
	NULL
};

/*_ 項目を表示するかどうか _*/
static mode_t dev_oc_ind_attrs_are_visible(struct kobject *kobj, struct attribute *a, int n)
{
	struct device *dev = container_of(kobj, struct device, kobj);
	struct usb_device *udev = to_usb_device(dev);
	
	if( a == &dev_attr_oc_ind.attr ){
		if( udev->parent != NULL )
			return 0;		/*_ 親が居る == ルートハブ以外のデバイスなら、項目を表示しない。 _*/
	}
	return a->mode;
}

/*_ sysfsにoc_indを登録する為のエントリ _*/
const struct attribute_group dev_oc_ind_attr_grp = {
	.attrs =		dev_oc_ind_attrs,
	.is_visible =	dev_oc_ind_attrs_are_visible,
};

#endif
