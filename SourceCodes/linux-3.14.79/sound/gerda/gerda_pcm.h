/* Copyright (C) 2015-2018 Panasonic Semiconductor Solutions Co., Ltd. */

#ifndef GERDA_PCM_H__
#define GERDA_PCM_H__

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/spinlock.h>
#include <linux/timer.h>
#include <linux/platform_device.h>

#include <sound/core.h>
#include <sound/initval.h>
#include <sound/asound.h>
#include <sound/pcm.h>
#include <sound/pcm_params.h>
#include <sound/hwdep.h>
#include <sound/control.h>


#include <iscdrv.h>
#include <icc_com.h>

/* for iscdrv.h */
//extern int isc_send(unsigned int sysid, unsigned int channel, const void *buf, unsigned int size);
//extern int isc_receive(unsigned int channel, void *buf, unsigned int size);

#define CONFIG_SND_SOC_GERDA_PCM_DEBUG

//for warning
#ifdef __KERNEL__
#  define PRINTF_WARN(fmt, args...)    \
    snd_printk(KERN_WARNING "%s: " fmt, GERDA_PCM_DEV_NAME, ##args)
#endif

//for notice
#ifdef __KERNEL__
#  define PRINTF_NOTE(fmt, args...)    \
    snd_printk(KERN_WARNING "%s: " fmt, GERDA_PCM_DEV_NAME, ##args)
#endif

//for debug
#ifdef CONFIG_SND_SOC_GERDA_PCM_DEBUG
#  ifdef __KERNEL__
#    define DPRINTF(fmt, args...) snd_printk(KERN_NOTICE fmt, ##args)
#  endif
#else
#  define DPRINTF(fmt, args...) no_printk(KERN_NOTICE fmt, ##args)
#endif //GERDA_PCM_DEBUG

#define GERDA_PCM_DEV_NAME       "gerda-pcm"

#define	GERDA_PCM_PCM_NUM		(3)

enum GERDA_PCM_DEV_IDX {
#if defined(GERDA_PCM_SOUNDCARD_CD_4_3_1)
	GERDA_PCM_DEV_PLAYBACK_0,
	GERDA_PCM_DEV_PLAYBACK_1,
	GERDA_PCM_DEV_PLAYBACK_2,
	GERDA_PCM_DEV_PLAYBACK_3,
	GERDA_PCM_DEV_CAPTURE_0,
	GERDA_PCM_DEV_CAPTURE_1,
	GERDA_PCM_DEV_CAPTURE_2,
#elif defined(GERDA_PCM_SOUNDCARD_CD_5_2_1)
	GERDA_PCM_DEV_PLAYBACK_0,
	GERDA_PCM_DEV_PLAYBACK_1,
	GERDA_PCM_DEV_PLAYBACK_2,
	GERDA_PCM_DEV_PLAYBACK_3,
	GERDA_PCM_DEV_PLAYBACK_4,
	GERDA_PCM_DEV_CAPTURE_0,
	GERDA_PCM_DEV_CAPTURE_1,
#elif defined(GERDA_PCM_SOUNDCARD_DEFAULT)
	GERDA_PCM_DEV_PLAYBACK_0,
	GERDA_PCM_DEV_PLAYBACK_1,
	GERDA_PCM_DEV_PLAYBACK_2,
	GERDA_PCM_DEV_CAPTURE_0,
	GERDA_PCM_DEV_CAPTURE_1,
#endif
	GERDA_PCM_DEV_NUM
};

enum GERDA_PCMIF_TYPE {
	GERDA_PCMIF_UNKNOWN,
	GERDA_PCMIF_PLAYBACK,
	GERDA_PCMIF_CAPTURE,
};

struct gerda_timer_ops {
	int (*create)(struct snd_pcm_substream *);
	void (*free)(struct snd_pcm_substream *);
	int (*prepare)(struct snd_pcm_substream *);
	int (*start)(struct snd_pcm_substream *);
	int (*stop)(struct snd_pcm_substream *);
	snd_pcm_uframes_t (*pointer)(struct snd_pcm_substream *);
};

struct gerda_pcm_dev;

struct gerda_pcm_chip {
	int ch;

	//chip record should have the field to hold the card pointer at least
	struct snd_card *card;

	//pcm playback/capture device
	struct snd_pcm *pcm[GERDA_PCM_PCM_NUM];

	//hwdep device
	struct snd_hwdep *hwdep;

	//device
	struct gerda_pcm_dev *device;

	//timer 
	const struct gerda_timer_ops *timer_ops;
};

struct gerda_isc_ch {
	EICC_ISCCH			read;
	EICC_ISCCH			write;
};

struct gerda_pcm_desc {
	struct resource	*res_phy;
	struct resource	*res;
	size_t			n_res;

	struct gerda_isc_ch		isc_ch;
	EICC_AUDIO_CH			channel;
	EICC_AUDIO_FS			fs;
	EICC_AUDIO_QUANT_BIT	quant;
	unsigned short			buffer_num;
	unsigned int			byte_p_frame;
	unsigned long			r_cursor;
	unsigned long			w_cursor;
	unsigned long			t_cursor;
	unsigned long			clear_cursor;
	unsigned long			send_cursor;
	unsigned long			data_size;
	unsigned char			write_over_flg;
	unsigned char			write_over_flg_drain;
	unsigned char			timer_over_flg;
	unsigned char			drain_wait_state;
	unsigned char			clr_wait_flg;
	unsigned char			capture_eos_wait_flg;
	snd_pcm_uframes_t		count_buff;
	snd_pcm_uframes_t		suspend_count;
#ifdef CAP_USE_OTHER_SEPARATE_PTR
	unsigned long			w_cursor_for_cb;	//frame
#endif

    /* 20170301 modified */
	unsigned long			buf_pos;
	unsigned char			init_wp_snd_cnt;

	void *private_data;
	
	unsigned long wait_time;
	unsigned long wait_time_capture;
};

struct gerda_pcm_dev {
	struct semaphore sem_dev;

	int ch;
	int card_index;
	char card_xid[16];

	struct gerda_pcm_desc *desc;
	struct snd_card *card;
	struct gerda_pcm_chip *chip;
//	struct snd_pcm *pcm;
//	struct snd_hwdep *hwdep;

//	struct mem_mapping *map_regs;

	struct platform_device *plat_dev;

//	struct mn2ws_pcm_pcmif play;
//	struct mn2ws_pcm_pcmif cap;
//	struct mn2ws_pcm_hwd hwd;

	void *private_data;
};


/* ISC definitions */
#pragma pack(1)
typedef struct _SICCMessage_Audio
{
        unsigned long                   ulDataAddr;                     /*!< 送信する共有メモリのアドレス */
        unsigned long                   ulDataSize;                     /*!< 送信する共有メモリのサイズ */
        signed long long                sllPTS;                         /*!< PTS(90kHz) */
        unsigned char                   ucEos;                          /*!< EOS */
        unsigned char                   ucAudioType;            /*!< オーディオのコーデック種別 */
        unsigned char                   ucChannel;                      /*!< オーディオのch数 */
        unsigned char                   ucFs;                           /*!< オーディオのFs */
        unsigned char                   ucQuantBit;                     /*!< オーディオのビット長 */
        unsigned char                   ucPCM; 	                        /*!< オーディオのPCM番号 */
        unsigned short                  usBuffNum;                      /*!< オーディオのバッファ段数 */
#ifdef CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
		unsigned long					ulLatency;						/*!< Latency[byte] */
#endif
} SICCMessage_Audio;

typedef struct _SICCMessage_Audio_R
{
        unsigned long                   ulDataAddr;                     /*!< 送信する共有メモリのアドレス */
        unsigned long                   ulDataSize;                     /*!< 送信する共有メモリのサイズ */
} SICCMessage_Audio_R;
#pragma pack()

#endif //GERDA_PCM_H__

