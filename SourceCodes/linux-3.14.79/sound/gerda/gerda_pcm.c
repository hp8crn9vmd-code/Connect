/*
 *  Dummy soundcard
 *  Copyright (c) by Jaroslav Kysela <perex@perex.cz>
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, write to the Free Software
 *   Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307 USA
 *
 *
 * ChangeLog
 * 2015-2018 Panasonic Semiconductor Solutions Co., Ltd.
 *      - Modefy for our hardware
 */

#include <linux/init.h>
#include <linux/err.h>
#include <linux/platform_device.h>
#include <linux/jiffies.h>
#include <linux/slab.h>
#include <linux/time.h>
#include <linux/wait.h>
#include <linux/hrtimer.h>
#include <linux/math64.h>
#include <linux/module.h>
#include <linux/delay.h>
#include <sound/core.h>
#include <sound/control.h>
#include <sound/tlv.h>
#include <sound/pcm.h>
#include <sound/rawmidi.h>
#include <sound/info.h>
#include <sound/initval.h>
#include <asm/io.h>

#define CAP_USE_OTHER_SEPARATE_PTR
#define CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
#include "gerda_pcm.h"

MODULE_AUTHOR("Panasonic Semiconductor Solutions Co., Ltd.");
MODULE_DESCRIPTION("Gerda-C Sound Card");
MODULE_LICENSE("GPL");

#define GERDA_FRAME_BUFF_COUNT (960)

#define GERDA_PCM_RECEIVE_FLAG_NONE			0x0
#define GERDA_PCM_RECEIVE_FLAG_TIMEOUT		0x1
#define GERDA_PCM_RECEIVE_FLAG_EOS			0x2
#define GERDA_PCM_RECEIVE_FLAG_STP			0x4
#define GERDA_PCM_RECEIVE_FLAG_CLR			0x8
#define GERDA_PCM_RECEIVE_FLAG_PREPARE		0x10


#define GERDA_PCM_DRAIN_NONE	0x0
#define GERDA_PCM_DRAIN_RUN		0x1
#define GERDA_PCM_DRAIN_WAIT	0x2

#define GERDA_PCM_CAPTURE_REQIN_NONE	0x0
#define GERDA_PCM_CAPTURE_REQIN_END		0x1
#define GERDA_PCM_CAPTURE_REQIN_ERR		0x2

#define GERDA_PCM_MAX_WAIT_TIME		(8 * 1000)	/* msec order */

static int gerda_pcm_open_device[GERDA_PCM_DEV_NUM];

struct timeval  tv2;
static int * gettime_sec(void)
{
    do_gettimeofday(&tv2);
    return (int)tv2.tv_sec;
}

#undef CONFIG_SND_SOC_GERDA_PCM_LOCAL_RESORCE
#ifndef CONFIG_HIGH_RES_TIMERS
#define CONFIG_HIGH_RES_TIMERS
#endif
#if 0
#define ALSA_KERN_LOG(fmt, args...) printk("[%d.%06d][alsa-gerda:%d] " fmt, gettime_sec(),tv2.tv_usec, __LINE__, ##args)
#else
#define ALSA_KERN_LOG(fmt, args...)
#endif
//int		alsa_log_buf_ptr = 0;
//char	alsa_log_buf[200*1024];
//#define ALSA_KERN_LOG2(fmt, args...) sprintf(&alsa_log_buf[alsa_log_buf_ptr], "[%d.%06d][alsa-gerda:%d] " fmt, gettime_sec(),tv2.tv_usec, __LINE__, ##args);alsa_log_buf_ptr+=128;

#define CONFIG_CAP_TIMER_WAKEUP_PER_PERIOD 2	/* Timer wakeup time per period */
#define CONFIG_CAP_ISC_LATENCY_PER_PERIOD  1	/* itron message time per period */
#define CONFIG_LATENCY_ALIGNMENT(a)  ( ((a+63)>>6)<<6 )	/* 64ByteAliment */
#define CONFIG_LATENCY_ALIGNMENT_ROUND_DOWN(a)  ( ((a)>>6)<<6 )	/* 64ByteAliment(切捨て) */

/* static variables */
static struct platform_device *gerda_pcm_plat_devs[GERDA_PCM_DEV_NUM];
static struct gerda_pcm_dev *gerda_pcm_devices = NULL;

/* prototype definitionsn */
static int gerda_pcm_probe(struct platform_device *device);
static int gerda_pcm_remove(struct platform_device *device);

static int gerda_pcm_dev_free(struct snd_device *device);

static int gerda_pcm_playback_open(struct snd_pcm_substream *substream);
static int gerda_pcm_playback_close(struct snd_pcm_substream *substream);
static int gerda_pcm_capture_open(struct snd_pcm_substream *substream);
static int gerda_pcm_capture_close(struct snd_pcm_substream *substream);
static int gerda_pcm_hw_params(struct snd_pcm_substream *substream, struct snd_pcm_hw_params *hw_params);
static int gerda_pcm_hw_free(struct snd_pcm_substream *substream);
static int gerda_pcm_playback_prepare(struct snd_pcm_substream *substream);
static int gerda_pcm_capture_prepare(struct snd_pcm_substream *substream);
static int gerda_pcm_playback_copy(struct snd_pcm_substream *substream,
			  int channel, snd_pcm_uframes_t pos,
			  void __user *dst, snd_pcm_uframes_t count);
static size_t gerda_pcm_capture_copy(struct snd_pcm_substream *substream,
			  int channel, snd_pcm_uframes_t pos,
			  void __user *dst, snd_pcm_uframes_t count);
static int gerda_pcm_playback_trigger(struct snd_pcm_substream *substream, int cmd);
static int gerda_pcm_capture_trigger(struct snd_pcm_substream *substream, int cmd);
static snd_pcm_uframes_t gerda_pcm_playback_pointer(struct snd_pcm_substream *substream);
static snd_pcm_uframes_t gerda_pcm_capture_pointer(struct snd_pcm_substream *substream);
static int gerda_pcm_capture_update_ptr(struct snd_pcm_substream *substream);

static int gerda_pcm_playback_last_wait(struct snd_pcm_substream *substream, int slp_flg);
static int gerda_pcm_capture_last_wait(struct snd_pcm_substream *substream);

static struct resource gerda_resources[GERDA_PCM_DEV_NUM];
static struct resource gerda_resources_phy[GERDA_PCM_DEV_NUM] = {
#if defined(GERDA_PCM_SOUNDCARD_CD_4_3_1)
    [GERDA_PCM_DEV_PLAYBACK_0] = {
        .start = ISCCH_AUDOUT0_ADDR,
        .end   = ISCCH_AUDOUT0_ADDR + ISCCH_AUDOUT0_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_1] = {
        .start = ISCCH_AUDOUT1_ADDR,
        .end   = ISCCH_AUDOUT1_ADDR + ISCCH_AUDOUT1_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_2] = {
        .start = ISCCH_AUDOUT2_ADDR,
        .end   = ISCCH_AUDOUT2_ADDR + ISCCH_AUDOUT2_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_3] = {
        .start = ISCCH_AUDOUT3_ADDR,
        .end   = ISCCH_AUDOUT3_ADDR + ISCCH_AUDOUT3_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_CAPTURE_0] = {
        .start = ISCCH_AUDIN0_ADDR,
        .end   = ISCCH_AUDIN0_ADDR + ISCCH_AUDIN0_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_CAPTURE_1] = {
        .start = ISCCH_AUDIN1_ADDR,
        .end   = ISCCH_AUDIN1_ADDR + ISCCH_AUDIN1_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_CAPTURE_2] = {
        .start = ISCCH_AUDIN2_ADDR,
        .end   = ISCCH_AUDIN2_ADDR + ISCCH_AUDIN2_SIZE,
        .flags = IORESOURCE_MEM,
    },
#elif defined(GERDA_PCM_SOUNDCARD_CD_5_2_1)
    [GERDA_PCM_DEV_PLAYBACK_0] = {
        .start = ISCCH_AUDOUT0_ADDR,
        .end   = ISCCH_AUDOUT0_ADDR + ISCCH_AUDOUT0_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_1] = {
        .start = ISCCH_AUDOUT1_ADDR,
        .end   = ISCCH_AUDOUT1_ADDR + ISCCH_AUDOUT1_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_2] = {
        .start = ISCCH_AUDOUT2_ADDR,
        .end   = ISCCH_AUDOUT2_ADDR + ISCCH_AUDOUT2_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_3] = {
        .start = ISCCH_AUDOUT3_ADDR,
        .end   = ISCCH_AUDOUT3_ADDR + ISCCH_AUDOUT3_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_4] = {
        .start = ISCCH_AUDOUT4_ADDR,
        .end   = ISCCH_AUDOUT4_ADDR + ISCCH_AUDOUT4_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_CAPTURE_0] = {
        .start = ISCCH_AUDIN0_ADDR,
        .end   = ISCCH_AUDIN0_ADDR + ISCCH_AUDIN0_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_CAPTURE_1] = {
        .start = ISCCH_AUDIN1_ADDR,
        .end   = ISCCH_AUDIN1_ADDR + ISCCH_AUDIN1_SIZE,
        .flags = IORESOURCE_MEM,
    },
#elif defined(GERDA_PCM_SOUNDCARD_DEFAULT)
    [GERDA_PCM_DEV_PLAYBACK_0] = {
        .start = ISCCH_AUDOUT0_ADDR,
        .end   = ISCCH_AUDOUT0_ADDR + ISCCH_AUDOUT0_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_1] = {
        .start = ISCCH_AUDOUT1_ADDR,
        .end   = ISCCH_AUDOUT1_ADDR + ISCCH_AUDOUT1_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_PLAYBACK_2] = {
        .start = ISCCH_AUDOUT2_ADDR,
        .end   = ISCCH_AUDOUT2_ADDR + ISCCH_AUDOUT2_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_CAPTURE_0] = {
        .start = ISCCH_AUDIN0_ADDR,
        .end   = ISCCH_AUDIN0_ADDR + ISCCH_AUDIN0_SIZE,
        .flags = IORESOURCE_MEM,
    },
    [GERDA_PCM_DEV_CAPTURE_1] = {

        .start = ISCCH_AUDIN1_ADDR,
        .end   = ISCCH_AUDIN1_ADDR + ISCCH_AUDIN1_SIZE,
        .flags = IORESOURCE_MEM,
    },
#endif
};

struct gerda_pcm_desc gerda_pcm[] = {
#if defined(GERDA_PCM_SOUNDCARD_CD_4_3_1)
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_0],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_0],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT0_ItoL,
						.write	= EICC_ISCCH_AUDOUT0_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_1],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_1],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT1_ItoL,
						.write	= EICC_ISCCH_AUDOUT1_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_2],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_2],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT2_ItoL,
						.write	= EICC_ISCCH_AUDOUT2_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_3],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_3],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT3_ItoL,
						.write	= EICC_ISCCH_AUDOUT3_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_CAPTURE_0],
		.res		= &gerda_resources[GERDA_PCM_DEV_CAPTURE_0],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDIN0_ItoL,
						.write	= EICC_ISCCH_AUDIN0_LtoI,
		},
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_CAPTURE_1],
		.res		= &gerda_resources[GERDA_PCM_DEV_CAPTURE_1],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDIN1_ItoL,
						.write	= EICC_ISCCH_AUDIN1_LtoI,
		},
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_CAPTURE_2],
		.res		= &gerda_resources[GERDA_PCM_DEV_CAPTURE_2],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDIN2_ItoL,
						.write	= EICC_ISCCH_AUDIN2_LtoI,
		},
	},
#elif defined(GERDA_PCM_SOUNDCARD_CD_5_2_1)
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_0],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_0],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT0_ItoL,
						.write	= EICC_ISCCH_AUDOUT0_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_1],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_1],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT1_ItoL,
						.write	= EICC_ISCCH_AUDOUT1_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_2],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_2],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT2_ItoL,
						.write	= EICC_ISCCH_AUDOUT2_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_3],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_3],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT3_ItoL,
						.write	= EICC_ISCCH_AUDOUT3_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_4],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_4],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT4_ItoL,
						.write	= EICC_ISCCH_AUDOUT4_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_CAPTURE_0],
		.res		= &gerda_resources[GERDA_PCM_DEV_CAPTURE_0],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDIN0_ItoL,
						.write	= EICC_ISCCH_AUDIN0_LtoI,
		},
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_CAPTURE_1],
		.res		= &gerda_resources[GERDA_PCM_DEV_CAPTURE_1],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDIN1_ItoL,
						.write	= EICC_ISCCH_AUDIN1_LtoI,
		},
	},
#elif defined(GERDA_PCM_SOUNDCARD_DEFAULT)
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_0],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_0],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT0_ItoL,
						.write	= EICC_ISCCH_AUDOUT0_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_1],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_1],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT1_ItoL,
						.write	= EICC_ISCCH_AUDOUT1_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_PLAYBACK_2],
		.res		= &gerda_resources[GERDA_PCM_DEV_PLAYBACK_2],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDOUT2_ItoL,
						.write	= EICC_ISCCH_AUDOUT2_LtoI,
		}
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_CAPTURE_0],
		.res		= &gerda_resources[GERDA_PCM_DEV_CAPTURE_0],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDIN0_ItoL,
						.write	= EICC_ISCCH_AUDIN0_LtoI,
		},
	},
	{
		.res_phy	= &gerda_resources_phy[GERDA_PCM_DEV_CAPTURE_1],
		.res		= &gerda_resources[GERDA_PCM_DEV_CAPTURE_1],
		.n_res		= 2,
		.isc_ch		= {
						.read	= EICC_ISCCH_AUDIN1_ItoL,
						.write	= EICC_ISCCH_AUDIN1_LtoI,
		},
	},
#endif
};

/* hardware definition */
static struct snd_pcm_hardware gerda_pcm_playback_hw = {
	.info = (SNDRV_PCM_INFO_INTERLEAVED|SNDRV_PCM_INFO_BLOCK_TRANSFER|SNDRV_PCM_INFO_MMAP_VALID|
			 SNDRV_PCM_INFO_PAUSE),
	.formats =          (SNDRV_PCM_FMTBIT_S16_LE|SNDRV_PCM_FMTBIT_S24_LE),
	/* SNDRV_PCM_RATE_KNOT -> 12000, 24000 Hz, limit with constraint list */
	.rates =            (SNDRV_PCM_RATE_KNOT|SNDRV_PCM_RATE_8000_48000|SNDRV_PCM_RATE_88200|
						 SNDRV_PCM_RATE_96000|SNDRV_PCM_RATE_176400|SNDRV_PCM_RATE_192000),
	.rate_min =         8000,
	.rate_max =         192000,
	.channels_min =     1,
#if defined(GERDA_PCM_SOUNDCARD_CD_4_3_1)
	.channels_max =     8,
#elif defined(GERDA_PCM_SOUNDCARD_CD_5_2_1)
	.channels_max =     8,
#elif defined(GERDA_PCM_SOUNDCARD_DEFAULT)
	.channels_max =     2,
#endif
	.buffer_bytes_max = ISCCH_AUDOUT0_SIZE,
	.period_bytes_min = 64,
	.period_bytes_max = (ISCCH_AUDOUT0_SIZE/2),
	.periods_min =      3,										/* ALSA_coreのバッファ遷移判定より、3以上が必須 */
	.periods_max =      5,										/* 高FSで、1回の転送期間が小さくなり過ぎないように制限：latency=100msに対し、最小20msまで */
};

static struct snd_pcm_hardware gerda_pcm_capture_hw = {
	.info = (SNDRV_PCM_INFO_INTERLEAVED|SNDRV_PCM_INFO_BLOCK_TRANSFER|SNDRV_PCM_INFO_MMAP_VALID),
	.formats =          (SNDRV_PCM_FMTBIT_S16_LE|SNDRV_PCM_FMTBIT_S24_LE),
	/* SNDRV_PCM_RATE_KNOT -> 24000 Hz, limit with constraint list */
	.rates =            (SNDRV_PCM_RATE_KNOT|SNDRV_PCM_RATE_8000|SNDRV_PCM_RATE_16000|SNDRV_PCM_RATE_48000),
	.rate_min =         8000,
	.rate_max =         48000,
	.channels_min =     1,
#if defined(GERDA_PCM_SOUNDCARD_CD_4_3_1)
	.channels_max =     8,
#elif defined(GERDA_PCM_SOUNDCARD_CD_5_2_1)
	.channels_max =     8,
#elif defined(GERDA_PCM_SOUNDCARD_DEFAULT)
	.channels_max =     2,
#endif
	.buffer_bytes_max = ISCCH_AUDIN0_SIZE,
	.period_bytes_min = 64,
	.period_bytes_max = (ISCCH_AUDIN0_SIZE/2),
	.periods_min =      3,
	.periods_max =      128,
};

/* operators */
static struct snd_pcm_ops gerda_pcm_playback_ops = {
	.open =        gerda_pcm_playback_open,
	.close =       gerda_pcm_playback_close,
	.ioctl =       snd_pcm_lib_ioctl,
	.hw_params =   gerda_pcm_hw_params,
	.hw_free =     gerda_pcm_hw_free,
	.prepare =     gerda_pcm_playback_prepare,
	.copy =		   gerda_pcm_playback_copy,
	.trigger =     gerda_pcm_playback_trigger,
	.pointer =     gerda_pcm_playback_pointer,
};

/* operators */
static struct snd_pcm_ops gerda_pcm_capture_ops = {
	.open =        gerda_pcm_capture_open,
	.close =       gerda_pcm_capture_close,
	.ioctl =       snd_pcm_lib_ioctl,
	.hw_params =   gerda_pcm_hw_params,
	.hw_free =     gerda_pcm_hw_free,
	.prepare =     gerda_pcm_capture_prepare,
	.copy =	       gerda_pcm_capture_copy,
	.trigger =     gerda_pcm_capture_trigger,
	.pointer =     gerda_pcm_capture_pointer,
};

static struct platform_driver gerda_pcm_plat_driver = {
	.probe      = gerda_pcm_probe,
	.remove     = gerda_pcm_remove,
	.shutdown   = NULL,
	.suspend    = NULL,
	.resume     = NULL,
	.driver     = {
		.name   = "(initialize later)",
	},
};

struct snd_gerda {
	struct snd_card *card;
//	struct snd_pcm *pcm;
	struct snd_pcm_hardware pcm_hw;
	int ch;
	int play_devs;
	int cap_devs;
};

static int gerda_isc_send_audio_message(EICC_ISCCH isc_ch, SICCMessage_Audio *msg)
{
	int  err, ret = 0;

	err = isc_send(ICC_ISC_SYS_ID_CPU0, isc_ch, msg, sizeof(SICCMessage_Audio));
	if (err >= 0) {
		ret = 0;
	}
	else if (err == ISC_ERR_NOMEM) {
		PRINTF_WARN("isc_send failed (ISC_ERR_NOMEM)\n");
		ret = -1;
	}
	else {
		PRINTF_WARN("[Error %d]isc_send failed (other)\n", err);
		ret = -2;
	}

	return ret;
}

static int gerda_isc_receive_audio_message(EICC_ISCCH isc_ch, SICCMessage_Audio_R *msg, unsigned long tout_ms)
{
    int  err, cnt, ret = 0;

	cnt = (tout_ms+15)/16;

	while(1) {
		err = isc_receive(isc_ch, msg, sizeof(SICCMessage_Audio_R));
		if (err >= 0) {
//			ALSA_KERN_LOG("%s() SUCCESS!!!! \n", __FUNCTION__);
			ret = 0;
			break;
		}
		else if (err == ISC_ERR_NODATA) {
			if (cnt > 0) {
				mdelay(16);
				cnt--;
				continue;
			}
			//PRINTF_WARN("isc_receive failed (ISC_ERR_NODATA)\n");
			ret = -1;
			break;
		}
		else {
			PRINTF_WARN("[Error %d] isc_receive failed (other)\n", err);
			ret = -2;
			break;
		} 
	}

    return ret;
}
static int gerda_playback_send_audio_message(struct snd_pcm_substream *substream, unsigned long addr, unsigned long size, unsigned long buff_num)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
//	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;
	SICCMessage_Audio msg;
	int ret, eos;

	memset(&msg, 0, sizeof(SICCMessage_Audio));
	if((addr == EICC_AUDIO_EOS_ADR) && (size == EICC_AUDIO_EOS_SIZE)) {
		msg.ulDataAddr	= addr;
		msg.ucEos = 1;
	} else if((addr == EICC_AUDIO_PREPARE_ADR) && (size == EICC_AUDIO_PREPARE_SIZE)) {
		msg.ulDataAddr	= addr;
		msg.ucEos = 0;
	} else if((addr == EICC_AUDIO_CLR_ADR) && (size == EICC_AUDIO_CLR_SIZE)) {
		msg.ulDataAddr	= addr;
		msg.ucEos = 0;
	} else if((addr == EICC_AUDIO_STP_ADR) && (size == EICC_AUDIO_STP_SIZE)) {
		msg.ulDataAddr	= addr;
		msg.ucEos = 0;
	} else { /* Logical -> Physical */
		msg.ulDataAddr	= addr - d->desc->res->start + d->desc->res_phy->start;
		msg.ucEos = 0;
	}
	
	msg.ulDataSize	= size;
	msg.sllPTS		= 0;
	msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
	msg.ucChannel	= d->desc->channel;
	msg.ucFs		= d->desc->fs;
	msg.ucQuantBit	= d->desc->quant;
	msg.usBuffNum	= buff_num;
//	ALSA_KERN_LOG("%s(ch=%d) send_message addr=0x%08x, size=0x%x, eos=%d, channel=%d, fs=%d, ucq=%d, buff=%d\n", __func__, d->ch, msg.ulDataAddr, msg.ulDataSize, msg.ucEos, msg.ucChannel, msg.ucFs, msg.ucQuantBit, msg.usBuffNum);
	ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
	return ret;

}

static unsigned int gerda_playback_receive_audio_message(struct snd_pcm_substream *substream, unsigned int timeout_flg)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;
	SICCMessage_Audio_R msg;
	int ret, fs, timeout, cmd_count = 0;

    /* 20170301 modified */
	struct snd_pcm *pcm = substream->pcm;

	if((timeout_flg & GERDA_PCM_RECEIVE_FLAG_TIMEOUT) != 0) {
		switch(d->desc->fs){
		default:
		case EICC_AUDIO_FS_8:		fs = 8000;	break;
		case EICC_AUDIO_FS_11_025:	fs = 11025;	break;
		case EICC_AUDIO_FS_12:		fs = 12000;	break;
		case EICC_AUDIO_FS_16:		fs = 16000;	break;
		case EICC_AUDIO_FS_22_05:	fs = 22050;	break;
		case EICC_AUDIO_FS_24:		fs = 24000;	break;
		case EICC_AUDIO_FS_32:		fs = 32000;	break;
		case EICC_AUDIO_FS_44_1:	fs = 44100;	break;
		case EICC_AUDIO_FS_48:		fs = 48000;	break;
		case EICC_AUDIO_FS_88_2:	fs = 88200;	break;
		case EICC_AUDIO_FS_96:		fs = 96000;	break;
		case EICC_AUDIO_FS_176_4:	fs = 176400;	break;
		case EICC_AUDIO_FS_192:		fs = 192000;	break;
		}
		timeout = runtime->buffer_size * d->desc->byte_p_frame * 1000 / fs;
	} else {
		timeout = 0;
	}
	if((timeout_flg & (GERDA_PCM_RECEIVE_FLAG_EOS | GERDA_PCM_RECEIVE_FLAG_STP | GERDA_PCM_RECEIVE_FLAG_CLR)) != 0) {
		cmd_count = 10000000;
		ALSA_KERN_LOG("%s(ch=%d) [CMD] receive_audio_message FLG ON \n", __func__, d->ch);
	}

	while(1) {
		memset(&msg, 0, sizeof(SICCMessage_Audio_R));
		ret = gerda_isc_receive_audio_message(d->desc->isc_ch.read, &msg, timeout);
		if(ret < 0) {
			if(ret < -1) { ALSA_KERN_LOG("%s(ch=%d) [Timeout][ret=%d] receive_audio_message\n", __func__, d->ch, ret); }
//			ALSA_KERN_LOG("%s(ch=%d) [r_cursor noread] receive_audio_message\n", __func__, d->ch);
			if(cmd_count <= 0) {
				return GERDA_PCM_RECEIVE_FLAG_TIMEOUT;
			}
			cmd_count--;
		} else {
			/* If r_cusor is over memory size, write_over_flg set 0. */
			if(msg.ulDataAddr == EICC_AUDIO_EOS_ADR) { /* EOS MESSAGE */
				ALSA_KERN_LOG("%s(ch=%d) [EOS] receive_audio_message\n", __func__, d->ch);
				return GERDA_PCM_RECEIVE_FLAG_EOS;
			}
			else if(msg.ulDataAddr == EICC_AUDIO_STP_ADR) { /* STP MESSAGE */
				ALSA_KERN_LOG("%s(ch=%d) [STP] receive_audio_message\n", __func__, d->ch);
				return GERDA_PCM_RECEIVE_FLAG_STP;
			}
			else if(msg.ulDataAddr == EICC_AUDIO_CLR_ADR) { /* CLR MESSAGE */
				ALSA_KERN_LOG("%s(ch=%d) [CLR] receive_audio_message\n", __func__, d->ch);
				return GERDA_PCM_RECEIVE_FLAG_CLR;
			}
			else if(msg.ulDataAddr == EICC_AUDIO_PREPARE_ADR) { /* PREPARE MESSAGE */
				ALSA_KERN_LOG("%s(ch=%d) [ECNR OFF] receive_audio_message\n", __func__, d->ch);
				return GERDA_PCM_RECEIVE_FLAG_PREPARE;
			}
			else{
				/* Physical -> Logical */
				unsigned long cursor = (unsigned long)msg.ulDataAddr - d->desc->res_phy->start + d->desc->res->start + (unsigned long)msg.ulDataSize;
				if(cursor >= d->desc->res->end) {
					cursor = d->desc->res->start;
				}
				if(d->desc->r_cursor > cursor) {
					d->desc->write_over_flg = 0;
				}
//				ALSA_KERN_LOG("%s(ch=%d) [r_cursor 0x%08x] receive_audio_message c=0x%08x, dataaddr = 0x%08x, datasize = 0x%x, flg =%d\n",
//					__func__, d->ch, (unsigned long)d->desc->r_cursor, cursor, (unsigned long)msg.ulDataAddr, (unsigned long)msg.ulDataSize, d->desc->write_over_flg);
				d->desc->r_cursor = cursor;
			}
			if((timeout_flg & (GERDA_PCM_RECEIVE_FLAG_EOS | GERDA_PCM_RECEIVE_FLAG_STP | GERDA_PCM_RECEIVE_FLAG_CLR)) != 0) {
				cmd_count = 10000000;
			}
            /* 20170321 modified */
			if(pcm->device == 1){
				d->desc->buf_pos += ( (unsigned long)(msg.ulDataSize) >> 2);
				while (d->desc->buf_pos >= runtime->buffer_size) {
					d->desc->buf_pos -= runtime->buffer_size;
				}
			}
		}
	}

	return 0;
}
	
#ifdef CONFIG_HIGH_RES_TIMERS
/*
 * hrtimer interface
 */

struct gerda_hrtimer_pcm {
	ktime_t base_time;
	ktime_t period_time;
	atomic_t running;
	struct hrtimer timer;
	struct tasklet_struct tasklet;
	struct snd_pcm_substream *substream;
};

static void gerda_hrtimer_pcm_elapsed(unsigned long priv)
{
	struct gerda_hrtimer_pcm *dpcm = (struct gerda_hrtimer_pcm *)priv;
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(dpcm->substream);
	struct gerda_pcm_dev *d = chip->device;
	unsigned int timeout_flg;
	int ret;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	if( ( GERDA_PCM_DRAIN_WAIT == d->desc->drain_wait_state) || ( 1 == d->desc->clr_wait_flg)) {
		/*==========================*/
		/* 受信待ち処理             */
		/*==========================*/
		timeout_flg = gerda_playback_receive_audio_message(dpcm->substream, GERDA_PCM_RECEIVE_FLAG_NONE);
		/* EOS recieve */
		if(timeout_flg == GERDA_PCM_RECEIVE_FLAG_EOS){
			d->desc->drain_wait_state = GERDA_PCM_DRAIN_NONE;/* 受信完了 */
			ret = chip->timer_ops->stop(dpcm->substream);
		}
		/* CLR recieve */
		if(timeout_flg == GERDA_PCM_RECEIVE_FLAG_CLR){
			d->desc->drain_wait_state = GERDA_PCM_DRAIN_NONE;/* 受信完了 */
			d->desc->clr_wait_flg = 0;/* 受信完了 */
			ret = chip->timer_ops->stop(dpcm->substream);
		}
	}else{
		/*==========================*/
		/* 通常処理                 */
		/*==========================*/
		if (atomic_read(&dpcm->running))
			snd_pcm_period_elapsed(dpcm->substream);
	}
}

static void gerda_hrtimer_pcm_capture_elapsed(unsigned long priv)
{
	struct gerda_hrtimer_pcm *dpcm = (struct gerda_hrtimer_pcm *)priv;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);

	if (atomic_read(&dpcm->running)) {
		if (gerda_pcm_capture_update_ptr(dpcm->substream) == 0) {
			snd_pcm_period_elapsed(dpcm->substream);
		}
	}
}

static enum hrtimer_restart gerda_hrtimer_callback(struct hrtimer *timer)
{
	struct gerda_hrtimer_pcm *dpcm;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	dpcm = container_of(timer, struct gerda_hrtimer_pcm, timer);	/* 20170411 Kernel定義のマクロに対する指摘であるため問題なし *//* PRQA S 2810 */
	if (!atomic_read(&dpcm->running))
		return HRTIMER_NORESTART;
	tasklet_schedule(&dpcm->tasklet);
	hrtimer_forward_now(timer, dpcm->period_time);
	return HRTIMER_RESTART;
}

static int gerda_hrtimer_start(struct snd_pcm_substream *substream)
{
	struct gerda_hrtimer_pcm *dpcm = substream->runtime->private_data;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	dpcm->base_time = hrtimer_cb_get_time(&dpcm->timer);
	hrtimer_start(&dpcm->timer, dpcm->period_time, HRTIMER_MODE_REL);
	atomic_set(&dpcm->running, 1);
	return 0;
}

static int gerda_hrtimer_stop(struct snd_pcm_substream *substream)
{
	struct gerda_hrtimer_pcm *dpcm = substream->runtime->private_data;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	atomic_set(&dpcm->running, 0);
	hrtimer_cancel(&dpcm->timer);
	return 0;
}

static inline void gerda_hrtimer_sync(struct gerda_hrtimer_pcm *dpcm)
{
	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	tasklet_kill(&dpcm->tasklet);
}

static snd_pcm_uframes_t
gerda_hrtimer_pointer(struct snd_pcm_substream *substream)
{
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_hrtimer_pcm *dpcm = runtime->private_data;
	u64 delta;
	u32 pos;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	delta = ktime_us_delta(hrtimer_cb_get_time(&dpcm->timer), dpcm->base_time);
	delta = div_u64(delta * runtime->rate + 999999, 1000000);
	div_u64_rem(delta, runtime->buffer_size, &pos);
	return pos;
}

static int gerda_hrtimer_prepare(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct gerda_pcm_dev *d = chip->device;
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_hrtimer_pcm *dpcm = runtime->private_data;
	unsigned int period, rate;
	long sec;
	unsigned long nsecs;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	gerda_hrtimer_sync(dpcm);
	period = runtime->period_size;
	rate = runtime->rate;
	sec = period / rate;
	period %= rate;
//	nsecs = div_u64((u64)period * 1000000000UL + rate - 1, rate);
	nsecs = 4 * 1000 * 1000;
	d->desc->wait_time = nsecs / 1000 / 1000; /* nsec → msec */
	dpcm->period_time = ktime_set(sec, nsecs);
	ALSA_KERN_LOG("%s period_time = %lld\n", __FUNCTION__, dpcm->period_time);

	return 0;
}

static int gerda_hrtimer_create(struct snd_pcm_substream *substream)
{
	struct gerda_hrtimer_pcm *dpcm;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	dpcm = kzalloc(sizeof(*dpcm), GFP_KERNEL);
	if (!dpcm)
		return -ENOMEM;
	substream->runtime->private_data = dpcm;
	hrtimer_init(&dpcm->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	dpcm->timer.function = gerda_hrtimer_callback;
	dpcm->substream = substream;
	atomic_set(&dpcm->running, 0);
	tasklet_init(&dpcm->tasklet, gerda_hrtimer_pcm_elapsed,
		     (unsigned long)dpcm);
	return 0;
}

static int gerda_hrtimer_capture_prepare(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct gerda_pcm_dev *d = chip->device;
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_hrtimer_pcm *dpcm = runtime->private_data;
	unsigned int period, rate;
	long sec;
	unsigned long nsecs;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	gerda_hrtimer_sync(dpcm);

	period = runtime->period_size / CONFIG_CAP_TIMER_WAKEUP_PER_PERIOD;
	rate = runtime->rate;
	sec = period / rate;
	period %= rate;
//	nsecs = div_u64((u64)period * 1000000000UL + rate - 1, rate);
	nsecs = 4 * 1000 * 1000;
	d->desc->wait_time_capture = nsecs / 1000 / 1000; /* nsec → msec */
	dpcm->period_time = ktime_set(sec, nsecs);
	ALSA_KERN_LOG("%s period_time = %lld\n", __FUNCTION__, dpcm->period_time);

	return 0;
}

static int gerda_hrtimer_capture_create(struct snd_pcm_substream *substream)
{
	struct gerda_hrtimer_pcm *dpcm;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	dpcm = kzalloc(sizeof(*dpcm), GFP_KERNEL);
	if (!dpcm)
		return -ENOMEM;
	substream->runtime->private_data = dpcm;
	hrtimer_init(&dpcm->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	dpcm->timer.function = gerda_hrtimer_callback;
	dpcm->substream = substream;
	atomic_set(&dpcm->running, 0);
	tasklet_init(&dpcm->tasklet, gerda_hrtimer_pcm_capture_elapsed,
		     (unsigned long)dpcm);
	return 0;
}

static void gerda_hrtimer_free(struct snd_pcm_substream *substream)
{
	struct gerda_hrtimer_pcm *dpcm = substream->runtime->private_data;
	ALSA_KERN_LOG("%s\n", __FUNCTION__);
	gerda_hrtimer_sync(dpcm);
	kfree(dpcm);
}

static struct gerda_timer_ops gerda_hrtimer_ops = {
	.create =	gerda_hrtimer_create,
	.free =		gerda_hrtimer_free,
	.prepare =	gerda_hrtimer_prepare,
	.start =	gerda_hrtimer_start,
	.stop =		gerda_hrtimer_stop,
	.pointer =	gerda_hrtimer_pointer,
};

static struct gerda_timer_ops gerda_hrtimer_capture_ops = {
	.create =	gerda_hrtimer_capture_create,
	.free =		gerda_hrtimer_free,
	.prepare =	gerda_hrtimer_capture_prepare,
	.start =	gerda_hrtimer_start,
	.stop =		gerda_hrtimer_stop,
	.pointer =	gerda_hrtimer_pointer,
};

#endif /* CONFIG_HIGH_RES_TIMERS */

static int gerda_pcm_dev_free(struct snd_device *device)
{
	ALSA_KERN_LOG("%s\n", __func__);

	return 0;
}

/* The actual rates supported by GerdaC */
static unsigned int gerdac_playback_rates[] = {
  8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 
  88200, 96000, 176400, 192000
};
static struct snd_pcm_hw_constraint_list playback_constraints_rates = {
  .count = ARRAY_SIZE(gerdac_playback_rates),
  .list = gerdac_playback_rates,
  .mask = 0,
};

static unsigned int gerdac_capture_rates[] = {
  8000, 16000, 24000, 32000, 44100, 48000 
};
static struct snd_pcm_hw_constraint_list capture_constraints_rates = {
  .count = ARRAY_SIZE(gerdac_capture_rates),
  .list = gerdac_capture_rates,
  .mask = 0,
};

/* open callback */
static int gerda_pcm_playback_open(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;
	int ret;

	if(gerda_pcm_open_device[d->ch] == 0){
		gerda_pcm_open_device[d->ch] = 1;
	}else{
		printk("Audio device(%s, hw:%d,%d) is open busy error by \"%s(%d)\": thread \"%s(%d)\"\n",
		       substream->stream ? "capture" : "playback",
		       d->ch, substream->pcm->device,
		       current->group_leader ? current->group_leader->comm : current->comm,
		       current->tgid,
		       current->comm,
		       current->pid);
		return -EBUSY;
	}

	ALSA_KERN_LOG("%s(ch=%d, name=%s)\n", __func__, d->ch, substream->name);

	ALSA_KERN_LOG("[%s] runtime->access=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->access);
	ALSA_KERN_LOG("[%s] runtime->format=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->format);
	ALSA_KERN_LOG("[%s] runtime->channels=%d\n", __FUNCTION__, runtime->channels);
	ALSA_KERN_LOG("[%s] runtime->rate=%d\n", __FUNCTION__, runtime->rate);
	runtime->hw = gerda_pcm_playback_hw;

	/* 受信済みメッセージ初期化 */
	while(1){
		ret = gerda_playback_receive_audio_message(substream, GERDA_PCM_RECEIVE_FLAG_NONE);
		if(ret == GERDA_PCM_RECEIVE_FLAG_TIMEOUT){
			break;
		}
	}

	ret = gerda_playback_send_audio_message(substream, EICC_AUDIO_CLR_ADR, EICC_AUDIO_CLR_SIZE, 0);
	if(ret != 0){
		printk("Audio device(hw:%d,%d) fail send clear message.\n", d->ch, substream->pcm->device);
	}

	/* more hardware-initialization will be done here */
	//....

	chip->timer_ops = &gerda_hrtimer_ops;
	ret = chip->timer_ops->create(substream);
	if(ret < 0) {
		return ret;
	}
#ifdef CONFIG_SND_SOC_GERDA_PCM_LOCAL_RESORCE
	{
		static char resource[3][ISCCH_AUDOUT0_SIZE];
		d->desc->res->start = (unsigned long)(&(resource[d->ch]));
		d->desc->res->end   = d->desc->res->start + ISCCH_AUDOUT0_SIZE;
		d->desc->res->flags = IORESOURCE_MEM;
	}
#else
	d->desc->res->start = (int)ioremap_nocache(d->desc->res_phy->start, d->desc->res_phy->end - d->desc->res_phy->start);
	if ((void *)d->desc->res->start == NULL) {
		ALSA_KERN_LOG("[ERROR][%s] Cannot execute ioremap_nocache()\n", __FUNCTION__);
		ret = -ENOMEM;
	} else {
		d->desc->res->end   = d->desc->res->start + (d->desc->res_phy->end - d->desc->res_phy->start);
		d->desc->res->flags = IORESOURCE_MEM;
	}
#endif /* defined(AVCR_CONFIG_LD6B) */

	if(ret < 0) {
		chip->timer_ops->free(substream);
		return ret;
	}


	d->desc->drain_wait_state = GERDA_PCM_DRAIN_NONE;
	d->desc->clr_wait_flg = 0;
	d->desc->capture_eos_wait_flg = 0;

	snd_pcm_hw_constraint_list(runtime, 0, SNDRV_PCM_HW_PARAM_RATE, &playback_constraints_rates);

	printk("Audio device(%s, hw:%d,%d) is being used by \"%s(%d)\": thread \"%s(%d)\"\n",
	       substream->stream ? "capture" : "playback",
	       d->ch, substream->pcm->device,
	       current->group_leader ? current->group_leader->comm : current->comm,
	       current->tgid,
	       current->comm,
	       current->pid);

	return 0;
}

/* close callback */
static int gerda_pcm_playback_close(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;

	int ret;
	
	ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	ret = gerda_playback_send_audio_message(substream, EICC_AUDIO_CLR_ADR, EICC_AUDIO_CLR_SIZE, 0);
	if(ret != 0){
		printk("Audio device(hw:%d,%d) fail send clear message.\n", d->ch, substream->pcm->device);
	}

	/* gerda_isc_receive_audio_message() wait */
	ret = gerda_pcm_playback_last_wait(substream, 1);
	if(ret < 0){
		ALSA_KERN_LOG(" EOS/CLR err \n", __func__, d->ch);
	}
	/* the hardware-specific codes will be here */
	//....

	chip->timer_ops->free(substream);

	iounmap(d->desc->res->start);

	gerda_pcm_open_device[d->ch] = 0;
	
	printk("Audio device(%s, hw:%d,%d) is relesed by \"%s(%d)\": thread \"%s(%d)\"\n",
	       substream->stream ? "capture" : "playback",
	       d->ch, substream->pcm->device,
	       current->group_leader ? current->group_leader->comm : current->comm,
	       current->tgid,
	       current->comm,
	       current->pid);

	return 0;
}

/* open callback */
static int gerda_pcm_capture_open(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;
	int ret = 0;

	ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	if(gerda_pcm_open_device[d->ch] == 0){
		gerda_pcm_open_device[d->ch] = 1;
	}else{
		printk("Audio device(%s, hw:%d,%d) is open busy error by \"%s(%d)\": thread \"%s(%d)\"\n",
		       substream->stream ? "capture" : "playback",
		       d->ch, substream->pcm->device,
		       current->group_leader ? current->group_leader->comm : current->comm,
		       current->tgid,
		       current->comm,
		       current->pid);
		return -EBUSY;
	}

	/* 受信済みメッセージ初期化 */
	while(1){
		ret = gerda_playback_receive_audio_message(substream, GERDA_PCM_RECEIVE_FLAG_NONE);
		if(ret == GERDA_PCM_RECEIVE_FLAG_TIMEOUT){
			break;
		}
	}

	runtime->hw = gerda_pcm_capture_hw;

	chip->timer_ops = &gerda_hrtimer_capture_ops;
	ret = chip->timer_ops->create(substream);
	if(ret < 0) {
		return ret;
	}
#ifdef CONFIG_SND_SOC_GERDA_PCM_LOCAL_RESORCE
	{
		static char resource[3][ISCCH_AUDOUT0_SIZE];
		d->desc->res->start = (unsigned long)(&(resource[d->ch]));
		d->desc->res->end   = d->desc->res->start + ISCCH_AUDOUT0_SIZE;
		d->desc->res->flags = IORESOURCE_MEM;
	}
#else
	ALSA_KERN_LOG("[%s] ioremap_nocache(start=0x%08x)\n", __FUNCTION__, d->desc->res_phy->start);
	d->desc->res->start = (unsigned long)ioremap_nocache(d->desc->res_phy->start, d->desc->res_phy->end - d->desc->res_phy->start);
	if ((void *)d->desc->res->start == NULL) {
		ALSA_KERN_LOG("[ERROR][%s] Cannot execute ioremap_nocache()\n", __FUNCTION__);
		chip->timer_ops->free(substream);
		return -ENOMEM;
	}
	d->desc->res->end   = d->desc->res->start + (d->desc->res_phy->end - d->desc->res_phy->start);
	d->desc->res->flags = IORESOURCE_MEM;
#endif /* defined(AVCR_CONFIG_LD6B) */

	/* more hardware-initialization will be done here */
	//....
	d->desc->w_cursor = d->desc->res->start;
#ifdef CAP_USE_OTHER_SEPARATE_PTR
	d->desc->w_cursor_for_cb = 0;
#endif
	d->desc->r_cursor = d->desc->res->start;
	d->desc->send_cursor = d->desc->res->start;

	d->desc->drain_wait_state = GERDA_PCM_DRAIN_NONE;
	d->desc->clr_wait_flg = 0;
	d->desc->capture_eos_wait_flg = 0;

	snd_pcm_hw_constraint_list(runtime, 0, SNDRV_PCM_HW_PARAM_RATE, &capture_constraints_rates);

	printk("Audio device(%s, hw:%d,%d) is being used by \"%s(%d)\": thread \"%s(%d)\"\n",
	       substream->stream ? "capture" : "playback",
	       d->ch, substream->pcm->device,
	       current->group_leader ? current->group_leader->comm : current->comm,
	       current->tgid,
	       current->comm,
	       current->pid);

	return 0;
}

/* close callback */
static int gerda_pcm_capture_close(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;

	int ret;

	ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	/* the hardware-specific codes will be here */
	//....

	/* gerda_isc_receive_audio_message() wait(timeout 60ms) */
	ret = gerda_pcm_capture_last_wait(substream);
	if(ret < 0){
		ALSA_KERN_LOG(" EOS err \n", __func__, d->ch);
	}
	chip->timer_ops->free(substream);

	iounmap(d->desc->res->start);

	gerda_pcm_open_device[d->ch] = 0;
	
	printk("Audio device(%s, hw:%d,%d) is relesed by \"%s(%d)\": thread \"%s(%d)\"\n",
	       substream->stream ? "capture" : "playback",
	       d->ch, substream->pcm->device,
	       current->group_leader ? current->group_leader->comm : current->comm,
	       current->tgid,
	       current->comm,
	       current->pid);

	return 0;
}

/* hw_params callback */
static int gerda_pcm_hw_params(struct snd_pcm_substream *substream, struct snd_pcm_hw_params *hw_params)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;

    ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);
	ALSA_KERN_LOG("[%s] runtime->access=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->access);
	ALSA_KERN_LOG("[%s] runtime->format=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->format);
	ALSA_KERN_LOG("[%s] runtime->channels=%d\n", __FUNCTION__, runtime->channels);
	ALSA_KERN_LOG("[%s] runtime->rate=%d\n", __FUNCTION__, runtime->rate);
	ALSA_KERN_LOG("[%s] runtime->buffer_size=%d\n", __FUNCTION__, runtime->buffer_size);
	ALSA_KERN_LOG("[%s] runtime->hw.buffer_bytes.max=%d\n", __FUNCTION__, runtime->hw.buffer_bytes_max);
	ALSA_KERN_LOG("[%s] params_buffer_bytese=%d\n", __FUNCTION__, params_buffer_bytes(hw_params));

	runtime->dma_bytes = params_buffer_bytes(hw_params);
//	return snd_pcm_lib_malloc_pages(substream, params_buffer_bytes(hw_params));
	return 0;
}

/* hw_free callback */
static int gerda_pcm_hw_free(struct snd_pcm_substream *substream)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;

    ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

//	return snd_pcm_lib_free_pages(substream);
	return 0;
}

/* prepare callback */
static int gerda_pcm_playback_prepare(struct snd_pcm_substream *substream)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;
	struct snd_pcm *pcm = substream->pcm;
	unsigned int data_byte;

	int ret;
	int buff_num;
	
	ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);
	ALSA_KERN_LOG("[%s] runtime->access=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->access);
	ALSA_KERN_LOG("[%s] runtime->format=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->format);
	ALSA_KERN_LOG("[%s] runtime->channels=%d\n", __FUNCTION__, runtime->channels);
	ALSA_KERN_LOG("[%s] runtime->rate=%d\n", __FUNCTION__, runtime->rate);

	ALSA_KERN_LOG("gerda_pcm_devices(0x%08x), gerda_pcm(0x%08x)\n", (unsigned int)gerda_pcm_devices, (unsigned int)gerda_pcm);
	ALSA_KERN_LOG("d(0x%08x), d->desc(0x%08x)\n", (unsigned int)d, (unsigned int)d->desc);

	/*************************************/
	/* EOS待ち                           */
	/*************************************/
	/* gerda_isc_receive_audio_message() wait */
	ret = gerda_pcm_playback_last_wait(substream, 1);
	if(ret < 0){
		ALSA_KERN_LOG(" EOS/CLR err \n", __func__, d->ch);
		return -EINVAL;
	}
	/* set pcm parameters */
	switch(runtime->format){
	case SNDRV_PCM_FORMAT_S16_LE:
		d->desc->quant = EICC_AUDIO_QUANT_BIT_16;
		data_byte = 2;
		break;
	case SNDRV_PCM_FORMAT_S24_LE:
		d->desc->quant = EICC_AUDIO_QUANT_BIT_24;
		data_byte = 4;
		break;
	default:
		return -EINVAL;
	}

	switch(runtime->channels){
	case 1:
		d->desc->channel = EICC_AUDIO_CH_1;
		break;
	case 2:
		d->desc->channel = EICC_AUDIO_CH_2;
		break;
	case 4:
		d->desc->channel = EICC_AUDIO_CH_4;
		break;
	case 6:
		d->desc->channel = EICC_AUDIO_CH_6;
		break;
	case 8:
		d->desc->channel = EICC_AUDIO_CH_8;
		break;
	default:
		return -EINVAL;
	}

	switch(runtime->rate){
	case 8000:
		d->desc->fs = EICC_AUDIO_FS_8;
		break;
	case 11025:
		d->desc->fs = EICC_AUDIO_FS_11_025;
		break;
	case 12000:
		d->desc->fs = EICC_AUDIO_FS_12;
		break;
	case 16000:
		d->desc->fs = EICC_AUDIO_FS_16;
		break;
	case 22050:
		d->desc->fs = EICC_AUDIO_FS_22_05;
		break;
	case 24000:
		d->desc->fs = EICC_AUDIO_FS_24;
		break;
	case 32000:
		d->desc->fs = EICC_AUDIO_FS_32;
		break;
	case 44100:
		d->desc->fs = EICC_AUDIO_FS_44_1;
		break;
	case 48000:
		d->desc->fs = EICC_AUDIO_FS_48;
		break;
	case 88200:
		d->desc->fs = EICC_AUDIO_FS_88_2;
		break;
	case 96000:
		d->desc->fs = EICC_AUDIO_FS_96;
		break;
	case 176400:
		d->desc->fs = EICC_AUDIO_FS_176_4;
		break;
	case 192000:
		d->desc->fs = EICC_AUDIO_FS_192;
		break;
	default:
		return -EINVAL;
	}

	d->desc->byte_p_frame = runtime->channels * data_byte;

	/*=============================================================================*/
	/* 2015/08/27 data_size計算は、period_sizeを６４ビットアライメントした値に設定 */
	/*            タイマー周期がperiod_size時間なので、転送サイズをperiod_sizeに   */
	/*            することで、一回の送信を最大２回までに抑制している               */
	/*            ISCドライバのバッファ段数が16で、各chごとに２までとする          */
	/*            現状64ビットアライメント対応で、下位６ビット切り捨てている       */
	/*            また、設定上、64バイト以下にはならないようにしています。         */
	/*            gerda_pcm_playback_hw設定で、period_bytes_min / channels_max     */
	/*            がperiod_sizeの最小値になる。現状は(256/2)=128                   */
	/*=============================================================================*/
    /* 20170321 modified */
	if(pcm->device == 1){
//		d->desc->data_size = CONFIG_LATENCY_ALIGNMENT(runtime->rate * runtime->frame_bits / 8 / 100);
		d->desc->data_size = CONFIG_LATENCY_ALIGNMENT_ROUND_DOWN( runtime->period_size * d->desc->byte_p_frame);
	}else{
//		d->desc->data_size = GERDA_FRAME_BUFF_COUNT * runtime->frame_bits / 8;
//		d->desc->data_size = CONFIG_LATENCY_ALIGNMENT(runtime->rate * runtime->frame_bits / 8 / 100);
		d->desc->data_size = CONFIG_LATENCY_ALIGNMENT_ROUND_DOWN( runtime->period_size * d->desc->byte_p_frame);
	}
	
	ALSA_KERN_LOG("[%s] d->desc->data_size=%d\n", __FUNCTION__, d->desc->data_size);

	ALSA_KERN_LOG("[%s] runtime->buffer_size=%d\n", __FUNCTION__, runtime->buffer_size);
	ALSA_KERN_LOG("[%s] runtime->hw.buffer_bytes.max=%d\n", __FUNCTION__, runtime->hw.buffer_bytes_max);
#if 1 // TODO
	d->desc->suspend_count = 0;
	d->desc->w_cursor = d->desc->res->start;
	d->desc->r_cursor = d->desc->res->start;
	d->desc->t_cursor = d->desc->res->start;
	d->desc->send_cursor = d->desc->res->start;
	d->desc->clear_cursor = d->desc->w_cursor;
	d->desc->write_over_flg = 0;
	d->desc->write_over_flg_drain = 0;
	d->desc->timer_over_flg = 0;
#endif
    /* 20170321 modified */
	if(pcm->device == 1){
		d->desc->buf_pos = 0;
		d->desc->init_wp_snd_cnt = 0;
	}
	d->desc->count_buff = 0;

	buff_num = (d->desc->res->end - d->desc->res->start) / d->desc->data_size;
	if(runtime->status->state == SNDRV_PCM_STATE_SETUP)
	{
		SICCMessage_Audio msg;
		
		memset(&msg, 0, sizeof(SICCMessage_Audio));
		msg.ulDataAddr	= EICC_AUDIO_PREPARE_ADR;
		msg.ucEos = 0;
		msg.ulDataSize	= EICC_AUDIO_PREPARE_SIZE;
		msg.sllPTS		= 0;
		msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
		msg.ucChannel	= d->desc->channel;
		msg.ucFs		= d->desc->fs;
		msg.ucQuantBit	= d->desc->quant;
		msg.ucPCM		= pcm->device;
		msg.usBuffNum	= buff_num;
		ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
		if(ret != 0)
		{
			return -EINVAL;
		}
		else
		{
			/* ITRONの再生開始準備が終了する(PREPAREの返却が実施される)まで待つ */
			ret = gerda_playback_receive_audio_message(substream, (GERDA_PCM_RECEIVE_FLAG_PREPARE));
			if(ret != GERDA_PCM_RECEIVE_FLAG_PREPARE){
				int count = 0;
				while(1){
					ret = gerda_playback_receive_audio_message(substream, (GERDA_PCM_RECEIVE_FLAG_PREPARE));
					if(ret == GERDA_PCM_RECEIVE_FLAG_PREPARE){
						break;
					}else if(ret != GERDA_PCM_RECEIVE_FLAG_TIMEOUT){
						continue;
					}else if(count > 500){
						return -EINVAL;
					}
					count++;
					msleep(1);
				}
			}
		}
	}

	return chip->timer_ops->prepare(substream);
}
static int gerda_pcm_capture_prepare(struct snd_pcm_substream *substream)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;
	unsigned int data_byte;

	int ret;
	int buff_num;
	
	ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);
	ALSA_KERN_LOG("[%s] runtime->access=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->access);
	ALSA_KERN_LOG("[%s] runtime->format=0x%016llx\n", __FUNCTION__, (unsigned long long)runtime->format);
	ALSA_KERN_LOG("[%s] runtime->channels=%d\n", __FUNCTION__, runtime->channels);
	ALSA_KERN_LOG("[%s] runtime->rate=%d\n", __FUNCTION__, runtime->rate);

	ALSA_KERN_LOG("gerda_pcm_devices(0x%08x), gerda_pcm(0x%08x)\n", (unsigned int)gerda_pcm_devices, (unsigned int)gerda_pcm);
	ALSA_KERN_LOG("d(0x%08x), d->desc(0x%08x)\n", (unsigned int)d, (unsigned int)d->desc);

	/*************************************/
	/* EOS待ち                           */
	/*************************************/
	/* gerda_isc_receive_audio_message() wait */
	ret = gerda_pcm_capture_last_wait(substream);
	if(ret < 0){
		ALSA_KERN_LOG(" EOS/CLR err \n", __func__, d->ch);
		return -EINVAL;
	}
	/* set pcm parameters */
	switch(runtime->format){
	case SNDRV_PCM_FORMAT_S16_LE:
		d->desc->quant = EICC_AUDIO_QUANT_BIT_16;
		data_byte = 2;
		break;
	case SNDRV_PCM_FORMAT_S24_LE:
		d->desc->quant = EICC_AUDIO_QUANT_BIT_24;
		data_byte = 4;
		break;
	default:
		return -EINVAL;
	}

	switch(runtime->channels){
	case 1:
		d->desc->channel = EICC_AUDIO_CH_1;
		break;
	case 2:
		d->desc->channel = EICC_AUDIO_CH_2;
		break;
	case 4:
		d->desc->channel = EICC_AUDIO_CH_4;
		break;
	case 6:
		d->desc->channel = EICC_AUDIO_CH_6;
		break;
	case 8:
		d->desc->channel = EICC_AUDIO_CH_8;
		break;
	default:
		return -EINVAL;
	}

	switch(runtime->rate){
	case 8000:
		d->desc->fs = EICC_AUDIO_FS_8;
		break;
	case 11025:
		d->desc->fs = EICC_AUDIO_FS_11_025;
		break;
	case 12000:
		d->desc->fs = EICC_AUDIO_FS_12;
		break;
	case 16000:
		d->desc->fs = EICC_AUDIO_FS_16;
		break;
	case 22050:
		d->desc->fs = EICC_AUDIO_FS_22_05;
		break;
	case 24000:
		d->desc->fs = EICC_AUDIO_FS_24;
		break;
	case 32000:
		d->desc->fs = EICC_AUDIO_FS_32;
		break;
	case 44100:
		d->desc->fs = EICC_AUDIO_FS_44_1;
		break;
	case 48000:
		d->desc->fs = EICC_AUDIO_FS_48;
		break;
	case 88200:
		d->desc->fs = EICC_AUDIO_FS_88_2;
		break;
	case 96000:
		d->desc->fs = EICC_AUDIO_FS_96;
		break;
	case 176400:
		d->desc->fs = EICC_AUDIO_FS_176_4;
		break;
	case 192000:
		d->desc->fs = EICC_AUDIO_FS_192;
		break;
	default:
		return -EINVAL;
	}

	d->desc->byte_p_frame = runtime->channels * data_byte;
//	d->desc->data_size = GERDA_FRAME_BUFF_COUNT * runtime->frame_bits / 8;
	/* 10ms単位のデータサイズ */
	d->desc->data_size = CONFIG_LATENCY_ALIGNMENT(runtime->rate * runtime->frame_bits / 8 / 100);
	ALSA_KERN_LOG("[%s] d->desc->data_size=%d\n", __FUNCTION__, d->desc->data_size);

	ALSA_KERN_LOG("[%s] runtime->buffer_size=%d\n", __FUNCTION__, runtime->buffer_size);
	ALSA_KERN_LOG("[%s] runtime->hw.buffer_bytes.max=%d\n", __FUNCTION__, runtime->hw.buffer_bytes_max);
#if 1 // TODO
	d->desc->suspend_count = 0;
	d->desc->w_cursor = d->desc->res->start;
	d->desc->r_cursor = d->desc->res->start;
	d->desc->t_cursor = d->desc->res->start;
	d->desc->send_cursor = d->desc->res->start;
	d->desc->clear_cursor = d->desc->w_cursor;
	d->desc->write_over_flg = 0;
	d->desc->write_over_flg_drain = 0;
	d->desc->timer_over_flg = 0;
#endif
	d->desc->count_buff = 0;

	buff_num = (d->desc->res->end - d->desc->res->start) / d->desc->data_size;
	if(runtime->status->state == SNDRV_PCM_STATE_SETUP)
	{
		SICCMessage_Audio msg;
		
		memset(&msg, 0, sizeof(SICCMessage_Audio));
		msg.ulDataAddr	= EICC_AUDIO_PREPARE_ADR;
		msg.ucEos = 0;
		msg.ulDataSize	= EICC_AUDIO_PREPARE_SIZE;
		msg.sllPTS		= 0;
		msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
		msg.ucChannel	= d->desc->channel;
		msg.ucFs		= d->desc->fs;
		msg.ucQuantBit	= d->desc->quant;
		msg.ucPCM		= 0;
		msg.usBuffNum	= buff_num;
		ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
		if(ret != 0)
		{
			return -EINVAL;
		}
		else
		{
			ret = gerda_playback_receive_audio_message(substream, (GERDA_PCM_RECEIVE_FLAG_PREPARE));
			if(ret != GERDA_PCM_RECEIVE_FLAG_PREPARE)
			{
				int count = 0;
				while(1){
					ret = gerda_playback_receive_audio_message(substream, (GERDA_PCM_RECEIVE_FLAG_PREPARE));
					if(ret == GERDA_PCM_RECEIVE_FLAG_PREPARE){
						break;
					}else if(ret != GERDA_PCM_RECEIVE_FLAG_TIMEOUT){
						continue;
					}else if(count > 500){
						return -EINVAL;
					}
					count++;
					msleep(1);
				}
			}
		}
	}

	return chip->timer_ops->prepare(substream);
}

/* copy callback for playback*/
static int gerda_pcm_playback_copy(struct snd_pcm_substream *substream,
			  int channel, snd_pcm_uframes_t pos,
			  void __user *dst, snd_pcm_uframes_t count)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;

	SICCMessage_Audio msg;
	unsigned long end_addr, addr;
	unsigned int size = 0, buff_num, buff;
	unsigned int clear_size = 0;
	char over_flg = 0, clear_flg = 0;
	unsigned int timeout_flg;

    /* 20170301 modified */
	struct snd_pcm *pcm = substream->pcm;

    ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	/* Buffer Copy to common memory. */
	buff = d->desc->data_size;
	buff_num = (d->desc->res->end - d->desc->res->start) / buff;
	end_addr = d->desc->res->start + (buff_num * buff);
	size = count * runtime->frame_bits / 8;

	while(1) {
		addr = d->desc->w_cursor + size;
		over_flg = d->desc->write_over_flg;
		if(addr >= end_addr) {
			over_flg = 1;
			addr = addr - end_addr + d->desc->res->start;
		}
		if((over_flg == 1) && (d->desc->r_cursor < addr)) {
			ALSA_KERN_LOG("%s(ch=%d) [Buff Full] cursor=0x%08x, size=0x%x\n", __func__, d->ch, (unsigned int)d->desc->w_cursor, size);
			mdelay(400);
			timeout_flg = gerda_playback_receive_audio_message(substream, GERDA_PCM_RECEIVE_FLAG_NONE);
			if((timeout_flg & GERDA_PCM_RECEIVE_FLAG_NONE) != 0){
				return -EINVAL;
			}
		} else {
//			ALSA_KERN_LOG("%s(ch=%d) [No Buff Full] flg=%d, r=0x%08x, w=0x%08x, size=0x%x\n", __func__, d->ch, d->desc->write_over_flg, (unsigned int)d->desc->r_cursor, (unsigned int)d->desc->w_cursor, size);
			break;
		}
	}

	/* If w_cursor + size is over memory size, w_cursor goto start addr. */
	if(end_addr > (d->desc->w_cursor + size)) {
		copy_from_user((void* )d->desc->w_cursor, dst, size);
		d->desc->w_cursor += size;
	} else if(end_addr < (d->desc->w_cursor + size)) {
		int first_size, second_size;
		first_size = end_addr - d->desc->w_cursor;
		second_size = size - first_size;
		copy_from_user((void* )d->desc->w_cursor, dst, first_size);
		d->desc->w_cursor = d->desc->res->start;
		d->desc->write_over_flg = 1;
		d->desc->write_over_flg_drain = 1;
		copy_from_user((void* )d->desc->w_cursor, (dst+first_size), second_size);
		d->desc->w_cursor += second_size;
		d->desc->clear_cursor = d->desc->res->start;
	} else { /* end_addr == (d->desc->w_cursor + size) */
		copy_from_user((void* )d->desc->w_cursor, dst, size);
		d->desc->w_cursor = d->desc->res->start;
		d->desc->write_over_flg = 1;
		d->desc->write_over_flg_drain = 1;
		d->desc->clear_cursor = d->desc->res->start;
	}

	/* Buffer clear */
	if(d->desc->w_cursor >= d->desc->clear_cursor) {
		while(d->desc->clear_cursor <= d->desc->w_cursor) {
			d->desc->clear_cursor += buff;
			if(d->desc->clear_cursor > end_addr) {
				ALSA_KERN_LOG("%s(ch=%d) [Error] Over clear_cursor 0x%08x, w_cursor 0x%08x\n", __func__, d->ch, (unsigned int)d->desc->clear_cursor, (unsigned int)d->desc->w_cursor);
				d->desc->clear_cursor = end_addr;
				break;
			}
		}
		clear_size = d->desc->clear_cursor - d->desc->w_cursor;
		if(d->desc->write_over_flg == 1) {
			if(d->desc->clear_cursor > d->desc->r_cursor) {
				clear_size = d->desc->r_cursor - d->desc->w_cursor;
				d->desc->clear_cursor -= buff;
			}
		}
		memset((void* )d->desc->w_cursor, 0, clear_size);
	}

    /* 20170321 modified */
	if(pcm->device == 1){
		if(d->desc->init_wp_snd_cnt < 2) {
			int					ret2		= 0;
			unsigned int		size2		= d->desc->data_size;
			unsigned int		buff_num2	= (d->desc->res->end - d->desc->res->start) / size2;
			unsigned long		end_addr2	= d->desc->res->start + (buff_num2 * size2);

			snd_pcm_uframes_t	count2		= (d->desc->w_cursor - d->desc->res->start) / size2;
			unsigned long		t_cursor2	= d->desc->res->start + (count2 * size2);

			if (t_cursor2 < d->desc->send_cursor) {
				while((ret2 == 0) && (end_addr2 >= (d->desc->send_cursor + size2))) {
					if(d->desc->init_wp_snd_cnt >= 2) {
						break;
					}
					ret2 = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size2, buff_num2);
					if(ret2 != 0) {
						/* 他に適切な戻り値がない */
						return -EPIPE;
					} else {
						d->desc->send_cursor += size2;
						d->desc->init_wp_snd_cnt++;
					}
				}
				if(ret2 == 0) {
					d->desc->send_cursor = d->desc->res->start;
				}
			}
			while((ret2 == 0) && (t_cursor2 >= (d->desc->send_cursor + size2))) {
				if(d->desc->init_wp_snd_cnt >= 2) {
					break;
				}
				ret2 = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size2, buff_num2);
				if(ret2 != 0) {
					/* 他に適切な戻り値がない */
					return -EPIPE;
				} else {
					d->desc->send_cursor += size2;
					d->desc->init_wp_snd_cnt++;
				}
			}
		}
	}

	return size;
}

/* copy callback for capture */
static size_t gerda_pcm_capture_copy(struct snd_pcm_substream *substream,
			  int channel, snd_pcm_uframes_t pos,
			  void __user *dst, snd_pcm_uframes_t count)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;

	SICCMessage_Audio msg;
	unsigned long end_addr,delta;
	int buff_num, ret = 0;
	int remain_size;
	int remain_size_back;
	unsigned int latency;
	char send_flg = 0;
	size_t size = 0;

    ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	/* set up the hardware with the current configuration
	 * for example...
	 */
	latency = CONFIG_LATENCY_ALIGNMENT( runtime->period_size * d->desc->byte_p_frame / CONFIG_CAP_ISC_LATENCY_PER_PERIOD ) ;
	buff_num	= runtime->hw.buffer_bytes_max / latency;
	end_addr = d->desc->res->start + (buff_num * latency);

	size = count * runtime->frame_bits / 8;

	/* size check */
	if(size == 0){
		/* size 0 error */
		ALSA_KERN_LOG("%s(ch=%d) (size=%d Error) \n", __func__, d->ch,size);
		return size;
	}
	/* send check */
	if (d->desc->r_cursor + size <= end_addr) {
		/* Buffer Copy to common memory. */
		copy_to_user(dst, (void*)d->desc->r_cursor, size);
	} else {
		/* loop ring buffer */
		remain_size = (end_addr - d->desc->r_cursor);

		/* Buffer Copy to common memory. */
		copy_to_user(dst, (void*)d->desc->r_cursor, remain_size);
		/* Buffer Copy to common memory. */
		if((size-remain_size) > 0){
			copy_to_user(dst+remain_size, (void*)d->desc->res->start, (size-remain_size));
		}
	}
	/* If r_cursor is over memory size, w_cursor is set start addr. */
	d->desc->r_cursor += size;
	if (end_addr <= d->desc->r_cursor) {
		d->desc->r_cursor -= end_addr - d->desc->res->start;
	}
    /* r_cursorが一周したことを踏まえた上で、位置確認する */
	if (d->desc->r_cursor >= d->desc->send_cursor){
		delta = d->desc->r_cursor - d->desc->send_cursor;
		if (delta >= latency){
			send_flg = 1;
		}else{
			send_flg = 0;
		}
	}else{
		delta = (end_addr - d->desc->send_cursor) + (d->desc->r_cursor - d->desc->res->start);
		if (delta >= latency){
			send_flg = 2;
		}else{
			send_flg = 0;
		}
	}

	if (send_flg == 1){
		/* 分割送信 */
		while(delta >= latency){
			/* send write size */
			msg.ulDataAddr	= (d->desc->send_cursor - d->desc->res->start) + d->desc->res_phy->start;
			msg.ulDataSize	= latency;
			msg.sllPTS		= 0;
			msg.ucEos		= 0;
			msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
			msg.ucChannel	= d->desc->channel;
			msg.ucFs		= d->desc->fs;
			msg.ucQuantBit	= d->desc->quant;
#ifdef  CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
			msg.ulLatency	= latency;
#endif
			msg.usBuffNum	= runtime->hw.buffer_bytes_max / latency;
			ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
			if(ret != 0) {
				ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);
			}
			d->desc->send_cursor += msg.ulDataSize;
			if (end_addr <= d->desc->send_cursor) {
				d->desc->send_cursor -= end_addr - d->desc->res->start;
			}
			delta -= msg.ulDataSize;
		}
	}else if (send_flg == 2){
		remain_size = (end_addr - d->desc->send_cursor);
		remain_size_back = remain_size;
		while(remain_size_back >= latency){
			/* send write size */
			msg.ulDataAddr	= (d->desc->send_cursor - d->desc->res->start) + d->desc->res_phy->start;
			msg.ulDataSize	= latency;
			msg.sllPTS		= 0;
			msg.ucEos		= 0;
			msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
			msg.ucChannel	= d->desc->channel;
			msg.ucFs		= d->desc->fs;
			msg.ucQuantBit	= d->desc->quant;
	#ifdef  CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
			msg.ulLatency	= latency;
	#endif
			msg.usBuffNum	= runtime->hw.buffer_bytes_max / latency;
			ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
			if(ret != 0) { ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret); }
			d->desc->send_cursor += msg.ulDataSize;
			if (end_addr <= d->desc->send_cursor) {
				d->desc->send_cursor -= end_addr - d->desc->res->start;
			}
			remain_size_back -= msg.ulDataSize;
		}
		if((delta-remain_size) > 0){
			delta -= remain_size;
			while(delta >= latency){
				/* send write size */
				msg.ulDataAddr	= d->desc->res_phy->start;
				msg.ulDataSize	= latency;
				msg.sllPTS		= 0;
				msg.ucEos		= 0;
				msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
				msg.ucChannel	= d->desc->channel;
				msg.ucFs		= d->desc->fs;
				msg.ucQuantBit	= d->desc->quant;
#ifdef  CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
				msg.ulLatency	= latency;
#endif
				msg.usBuffNum	= runtime->hw.buffer_bytes_max / latency;
				ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
				if(ret != 0) { ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret); }
				d->desc->send_cursor += msg.ulDataSize;
				if (end_addr <= d->desc->send_cursor) {
					d->desc->send_cursor -= end_addr - d->desc->res->start;
				}
				delta -= msg.ulDataSize;
			}
		}
	}
	return size;
}

/* trigger callback for playback */
static int gerda_pcm_playback_trigger(struct snd_pcm_substream *substream, int cmd)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;
	unsigned int timeout_flg;
	unsigned long end_addr,delta;
	unsigned int latency;
	SICCMessage_Audio msg;
	int remain_size;
	int remain_size_back;

	int ret = 0, buff_num;

	ALSA_KERN_LOG("%s(ch=%d, cmd=%d)\n", __func__, d->ch, cmd);

	buff_num = (d->desc->res->end - d->desc->res->start) / d->desc->data_size;

	switch (cmd) {
	case SNDRV_PCM_TRIGGER_START:
		/* gerda_isc_receive_audio_message() wait */
		ret = gerda_pcm_playback_last_wait(substream, 0);
		if(ret < 0){
			ALSA_KERN_LOG(" EOS/CLR err \n", __func__, d->ch);
			return -EBUSY;
		}
	case SNDRV_PCM_TRIGGER_RESUME:	/* 20170411 breakしないのは意図動作 *//* PRQA S 2003 */
		return chip->timer_ops->start(substream);
	case SNDRV_PCM_TRIGGER_SUSPEND:
		return chip->timer_ops->stop(substream);
	case SNDRV_PCM_TRIGGER_STOP:
		{
			ALSA_KERN_LOG("SNDRV_PCM_TRIGGER_STOP(runtime->status->state =  %d) \n",runtime->status->state);
			if(runtime->status->state == SNDRV_PCM_STATE_DRAINING){
				if(GERDA_PCM_DRAIN_WAIT != d->desc->drain_wait_state){
					/* CLR送信 */
					int r = gerda_playback_send_audio_message(substream, EICC_AUDIO_CLR_ADR, EICC_AUDIO_CLR_SIZE, buff_num);
					if(r != 0) {
						ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message 2\n", __func__, d->ch, r);
						return -EINVAL;
					}
					d->desc->drain_wait_state = GERDA_PCM_DRAIN_WAIT;
				}
			}else if(runtime->status->state == SNDRV_PCM_STATE_RUNNING){
				if(0 == d->desc->clr_wait_flg){
					int r = gerda_playback_send_audio_message(substream, EICC_AUDIO_CLR_ADR, EICC_AUDIO_CLR_SIZE, buff_num);
					if(r != 0) {
						ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message 2\n", __func__, d->ch, r);
						return -EINVAL;
					}
					d->desc->clr_wait_flg = 1; /* CLRコマンド受信待ち */
				}
			}else{
				ret = chip->timer_ops->stop(substream);
			}
		}
		return ret;
	case SNDRV_PCM_TRIGGER_PAUSE_PUSH:
//		d->desc->suspend_count += chip->timer_ops->pointer(substream);
		ret = chip->timer_ops->stop(substream);
		{
			int r = gerda_playback_send_audio_message(substream, EICC_AUDIO_STP_ADR, EICC_AUDIO_STP_SIZE, buff_num);
			if(r != 0){
				ALSA_KERN_LOG("%s(ch=%d) [Error][r=%d] send_audio_message 3\n", __func__, d->ch, r);
				return -EINVAL;
			}
			timeout_flg = gerda_playback_receive_audio_message(substream, (GERDA_PCM_RECEIVE_FLAG_TIMEOUT | GERDA_PCM_RECEIVE_FLAG_STP));
			if((timeout_flg & GERDA_PCM_RECEIVE_FLAG_STP) != 0){
				return -EINVAL;
			}
		}
		return ret;
	case SNDRV_PCM_TRIGGER_PAUSE_RELEASE:
		return chip->timer_ops->start(substream);
	default:
		return -EINVAL;
	}

	return 0;
}

/* trigger callback for capture */
static int gerda_pcm_capture_trigger(struct snd_pcm_substream *substream, int cmd)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;

	SICCMessage_Audio msg;
	int ret;
	int fs,bytes;
	unsigned long latency;

    ALSA_KERN_LOG("%s(ch=%d,cmd=%x)\n", __func__, d->ch, cmd);

	switch (cmd) {
	case SNDRV_PCM_TRIGGER_START:
	case SNDRV_PCM_TRIGGER_RESUME:
		/**********************************/
		/* EOS待ち                        */
		/**********************************/
		ret = gerda_pcm_capture_last_wait(substream);
		if(ret < 0){
			ALSA_KERN_LOG(" EOS/CLR err \n", __func__, d->ch);
			return -EBUSY;
		}
		switch(d->desc->fs){
		case EICC_AUDIO_FS_8:		fs = 8000;	break;
		case EICC_AUDIO_FS_11_025:	fs = 11025;	break;
		case EICC_AUDIO_FS_12:		fs = 12000;	break;
		case EICC_AUDIO_FS_16:		fs = 16000;	break;
		case EICC_AUDIO_FS_22_05:	fs = 22050;	break;
		case EICC_AUDIO_FS_24:		fs = 24000;	break;
		case EICC_AUDIO_FS_32:		fs = 32000;	break;
		case EICC_AUDIO_FS_44_1:	fs = 44100;	break;
		case EICC_AUDIO_FS_48:		fs = 48000;	break;
		case EICC_AUDIO_FS_88_2:	fs = 88200;	break;
		case EICC_AUDIO_FS_96:		fs = 96000;	break;
		case EICC_AUDIO_FS_176_4:	fs = 176400;	break;
		case EICC_AUDIO_FS_192:		fs = 192000;	break;
		default:					fs = 44100; break;
		}
		switch(d->desc->quant){
		case EICC_AUDIO_QUANT_BIT_8:	bytes=1; break;
		case EICC_AUDIO_QUANT_BIT_16:	bytes=2; break;
		case EICC_AUDIO_QUANT_BIT_24:	bytes=3; break;
		case EICC_AUDIO_QUANT_BIT_32:	bytes=4; break;
		default:						bytes=2; break;
		}

		/* Audio Input Start */
		msg.ulDataAddr	= EICC_AUDIO_REQIN_ADR;
#ifdef  CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
		msg.ulDataSize	= 0;
#else
		msg.ulDataSize	= d->desc->fs;
#endif
		msg.sllPTS		= 0;
		msg.ucEos		= 0;
		msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
		msg.ucChannel	= d->desc->channel;
		msg.ucFs		= d->desc->fs;
		msg.ucQuantBit	= d->desc->quant;
		latency = CONFIG_LATENCY_ALIGNMENT( runtime->period_size * d->desc->byte_p_frame / CONFIG_CAP_ISC_LATENCY_PER_PERIOD ) ;
		msg.usBuffNum	= runtime->hw.buffer_bytes_max / latency;
#ifdef  CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
		msg.ulLatency	= latency;
#endif
		ALSA_KERN_LOG("send for REQIN\n");
		ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
		//ret...

		d->desc->r_cursor = d->desc->res->start;
		d->desc->w_cursor = d->desc->res->start;
		d->desc->send_cursor = d->desc->res->start;
#ifdef CAP_USE_OTHER_SEPARATE_PTR
		d->desc->w_cursor_for_cb = 0;
#endif
	    ALSA_KERN_LOG("%s(ulDataAddr        = 0x%08x) \n", __func__,msg.ulDataAddr );
	    ALSA_KERN_LOG("%s(ulDataSize        = %d) \n", __func__,msg.ulDataSize );
	    ALSA_KERN_LOG("%s(ucChannel         = %d) \n", __func__,msg.ucChannel );
	    ALSA_KERN_LOG("%s(ucFs              = %d) \n", __func__,msg.ucFs );
	    ALSA_KERN_LOG("%s(ucQuantBit        = %d) \n", __func__,msg.ucQuantBit );
	    ALSA_KERN_LOG("%s(usBuffNum         = %d) \n", __func__,msg.usBuffNum );
	    ALSA_KERN_LOG("%s(ulLatency         = %d) \n", __func__,msg.ulLatency );
		ALSA_KERN_LOG("%s(rate              = %d) \n", __func__,runtime->rate);
	    ALSA_KERN_LOG("%s(period_size       = %d) \n", __func__,runtime->period_size );
	    ALSA_KERN_LOG("%s(periods           = %d) \n", __func__,runtime->periods );
	    ALSA_KERN_LOG("%s(buffer_size       = %d) \n", __func__,runtime->buffer_size );
	    ALSA_KERN_LOG("%s(buffer_bytes_max  = %d) \n", __func__,runtime->hw.buffer_bytes_max );
	    ALSA_KERN_LOG("%s(byte_p_frame      = %d) \n", __func__,d->desc->byte_p_frame );

		//...
		//timer start
		ret = chip->timer_ops->start(substream);
		break;
	case SNDRV_PCM_TRIGGER_STOP:
	case SNDRV_PCM_TRIGGER_SUSPEND:
		if(d->desc->capture_eos_wait_flg == 1){
			/* EOSコマンド受信待ちなので、再度発行しない */
			return 0;
		}
		/* Audio Input End */
		msg.ulDataAddr	= EICC_AUDIO_EOS_ADR;
		msg.ulDataSize	= EICC_AUDIO_EOS_SIZE;
		msg.sllPTS		= 0;
		msg.ucEos		= 1;
		msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;
		msg.ucChannel	= d->desc->channel;
		msg.ucFs		= d->desc->fs;
		msg.ucQuantBit	= d->desc->quant;
		latency = CONFIG_LATENCY_ALIGNMENT( runtime->period_size * d->desc->byte_p_frame / CONFIG_CAP_ISC_LATENCY_PER_PERIOD ) ;
		msg.usBuffNum	= runtime->hw.buffer_bytes_max / latency;
#ifdef  CONFIG_SND_SOC_GERDA_NEW_CAPTURE_START_API
		msg.ulLatency	= latency;
#endif
		/* flag & status set */
		d->desc->capture_eos_wait_flg = 1;

		ret = gerda_isc_send_audio_message(d->desc->isc_ch.write, &msg);
		/* do something to stop the PCM engine */
		//....
		//don't stop timer.
		//timer will stop in callback.
		break;
	case SNDRV_PCM_TRIGGER_PAUSE_PUSH:
		break;
	case SNDRV_PCM_TRIGGER_PAUSE_RELEASE:
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

#if 0
#define set_send_msg(msg, dev, addr, size, buff_num) { \
	msg.ulDataAddr	= addr;                            \
	msg.ulDataSize	= size;                            \
	msg.sllPTS		= 0;                               \
	msg.ucEos		= 0; 	                           \
	msg.ucAudioType	= EICC_AUDIO_TYPE_LPCM;            \
	msg.ucChannel	= dev->desc->channel;              \
	msg.ucFs		= dev->desc->fs;                   \
	msg.ucQuantBit	= dev->desc->quant;                \
	msg.usBuffNum	= buff_num;                        \
}
#endif
/* playback pointer callback */
static snd_pcm_uframes_t gerda_pcm_playback_pointer(struct snd_pcm_substream *substream)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;

	snd_pcm_uframes_t count, count_buff,last_pos,delta_pos;
	int ret = 0, size, buff_num;
//	int times_quo, times_rem;
	unsigned long t_cursor, end_addr,delta,clear_size;
	char end_flg = 0;
	char underflow_clear_rest_flg = 0;
	unsigned int timeout_flg;
	int remain_size;
	int remain_size_back;

    /* 20170301 modified */
	struct snd_pcm *pcm = substream->pcm;

    ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

    /* 20170321 modified */
	if(pcm->device == 1){
		size = d->desc->data_size;
		buff_num = (d->desc->res->end - d->desc->res->start) / size;
		end_addr = d->desc->res->start + (buff_num * size);

		count = (d->desc->w_cursor - d->desc->res->start) / size;
		t_cursor = d->desc->res->start + (count * size);

		if (t_cursor < d->desc->send_cursor) {
			while((ret == 0) && (end_addr >= (d->desc->send_cursor + size))) {
#if 0	/* for debug */
				printk("[gerda_playback_send_audio_message]\tsend_cursor=0x%8x\tsize=%10d\tbuff_num=%10d\n", d->desc->send_cursor, size, buff_num);
#endif	/* for debug */
				ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
				if(ret != 0) {
					/* 他に適切な戻り値がない */
					return SNDRV_PCM_POS_XRUN;
				} else {
					d->desc->send_cursor += size;
				}
			}
			if(ret == 0) {
				d->desc->send_cursor = d->desc->res->start;
			}
		}
		while((ret == 0) && (t_cursor >= (d->desc->send_cursor + size))) {
#if 0	/* for debug */
			printk("[gerda_playback_send_audio_message]\tsend_cursor=0x%8x\tsize=%10d\tbuff_num=%10d\n", d->desc->send_cursor, size, buff_num);
#endif	/* for debug */
			ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
			if(ret != 0) {
				/* 他に適切な戻り値がない */
				return SNDRV_PCM_POS_XRUN;
			} else {
				d->desc->send_cursor += size;
			}
		}
	}else{
	   if( ( GERDA_PCM_DRAIN_WAIT == d->desc->drain_wait_state) || ( 1 == d->desc->clr_wait_flg) ){
		  /*===========================================================*/
		  /* 受信待ちならコールされないはずだが、フェールセーフ処理    */
		  /*===========================================================*/
		  return chip->timer_ops->pointer(substream);
	   }

		count_buff = chip->timer_ops->pointer(substream);
		count = count_buff - d->desc->count_buff + ((count_buff < d->desc->count_buff) ? runtime->buffer_size : 0);
		d->desc->count_buff = count_buff;

		buff_num = (d->desc->res->end - d->desc->res->start) / d->desc->data_size;
		end_addr = d->desc->res->start + (buff_num * d->desc->data_size);
//		times_quo = (count / GERDA_FRAME_BUFF_COUNT) % buff_num;
//		times_rem = count % GERDA_FRAME_BUFF_COUNT;
		t_cursor = d->desc->t_cursor + (count * runtime->frame_bits / 8);
		if(end_addr < t_cursor) {
			t_cursor = t_cursor - end_addr + d->desc->res->start;
			d->desc->write_over_flg_drain = 0;
		}
//		size = GERDA_FRAME_BUFF_COUNT * runtime->frame_bits / 8;
		size = d->desc->data_size;

		if(t_cursor < d->desc->send_cursor) {
			d->desc->timer_over_flg = 1;
		}
		if (runtime->status->state == SNDRV_PCM_STATE_DRAINING) {
			if ((d->desc->write_over_flg_drain == 0) && (t_cursor >= d->desc->w_cursor)) {
				/*===================================================================================================*/
				/* #46304 SNDRV_PCM_STATE_DRAINING中で、書き込みアドレスを越えたら、押し出し処理実行(EOS発行まで)    */
				/*===================================================================================================*/
				/* 最後のpos値の逆計算 */
				delta_pos =(t_cursor - d->desc->w_cursor) / (runtime->frame_bits / 8);
				if(delta_pos > count_buff){
					count_buff += runtime->buffer_size;
				}
				last_pos = count_buff - delta_pos;
				/*================================*/
				/* 押し出し処理                   */
				/*================================*/
				/* w_cursorとsend_cursorの位置関係*/
				if(d->desc->send_cursor <= d->desc->w_cursor) {
					/* delta =w_cursor - send_cursor   */
					delta = d->desc->w_cursor - d->desc->send_cursor;
					/* 固定送信 */
					while(delta >= size){
						ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
						if(ret != 0) {
//							ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);
							/* 他に適切な戻り値がない */
							return SNDRV_PCM_POS_XRUN;
						}
						d->desc->send_cursor += size;
						if (end_addr <= d->desc->send_cursor) {
							d->desc->send_cursor -= end_addr - d->desc->res->start;
						}
						delta -= size;
					}
				}else{
					/* delta = end_adr - send_cursor   */
					/* delta = (w_cursor - start_adr)  */
					delta = (end_addr - d->desc->send_cursor) + (d->desc->w_cursor - d->desc->res->start);
					/* 固定送信(end_adrまで) */
					remain_size = (end_addr - d->desc->send_cursor);
					remain_size_back = remain_size;
					while(remain_size_back >= size){
						ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
						if(ret != 0) {
//							ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);
							/* 他に適切な戻り値がない */
							return SNDRV_PCM_POS_XRUN;
						}
						d->desc->send_cursor += size;
						if (end_addr <= d->desc->send_cursor) {
							d->desc->send_cursor -= end_addr - d->desc->res->start;
						}
						remain_size_back -= size;
					}
					/* 固定送信(のこり) */
					if((delta-remain_size) > 0){
						delta -= remain_size;
						while(delta >= size){
							ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
							if(ret != 0) {
//								ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);
								/* 他に適切な戻り値がない */
								return SNDRV_PCM_POS_XRUN;
							}
							d->desc->send_cursor += size;
							if (end_addr <= d->desc->send_cursor) {
								d->desc->send_cursor -= end_addr - d->desc->res->start;
							}
							delta -= size;
						}
					}
				}
				/* 端数送信 */
				if(delta > 0){
					/* 端数を超えるエリアは、０クリアする */
					clear_size = size - delta;
					memset((void* )d->desc->w_cursor, 0, clear_size);
					/* 端数固定サイズ送信 */
					ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
					if(ret != 0) {
//						ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);
						/* 他に適切な戻り値がない */
						return SNDRV_PCM_POS_XRUN;
					}
					d->desc->send_cursor += size;
					if (end_addr <= d->desc->send_cursor) {
						d->desc->send_cursor -= end_addr - d->desc->res->start;
					}
				}
				/* 後処理 *//* 初期状態と同じようにそろえる */
				d->desc->w_cursor = d->desc->send_cursor;
				d->desc->t_cursor = d->desc->w_cursor;
				d->desc->clear_cursor = d->desc->w_cursor;
				/*====================================================================*/
				/* Buffer clear  2015/8/27                                            */
				/* 固定サイズの空きエリアは、従来処理(.copy)でクリアする処理          */
				/*====================================================================*/

				/* 受信処理 */
				timeout_flg = gerda_playback_receive_audio_message(substream, GERDA_PCM_RECEIVE_FLAG_NONE);

				/*================================*/
				/* EOS発行                        */
				/*================================*/
				ret = gerda_playback_send_audio_message(substream, EICC_AUDIO_EOS_ADR, EICC_AUDIO_EOS_SIZE, buff_num);
				if(ret != 0) {
//					ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);
					/* 他に適切な戻り値がない */
					return SNDRV_PCM_POS_XRUN;
				}
				/* EOS受信待ち設定 */
				d->desc->drain_wait_state = GERDA_PCM_DRAIN_WAIT;

				/* 押し出ししたので最終位置を返す */
				return(last_pos);
			}
		}else {
			/* #46304 SNDRV_PCM_STATE_DRAINING以外のとき、アンダフロー判定する                    */
			if((d->desc->write_over_flg == 0) && (d->desc->timer_over_flg == 0) && (t_cursor >= d->desc->w_cursor)) {
				ALSA_KERN_LOG("%s(ch=%d) end_flg = 1, send_audio_message(1)\n", __func__, d->ch);
				d->desc->w_cursor = t_cursor;
				if(d->desc->w_cursor > d->desc->clear_cursor){
					d->desc->clear_cursor = t_cursor;
					underflow_clear_rest_flg = 1;
				}
				end_flg = 1;
				/* アンダーフロー発生 */
				return SNDRV_PCM_POS_XRUN;
			}
			if((d->desc->write_over_flg == 1) && (d->desc->timer_over_flg == 1) && (t_cursor >= d->desc->w_cursor)) {
				ALSA_KERN_LOG("%s(ch=%d) end_flg = 1, send_audio_message(2)\n", __func__, d->ch);
				d->desc->w_cursor = t_cursor;
				if(d->desc->w_cursor > d->desc->clear_cursor){
					d->desc->clear_cursor = t_cursor;
					underflow_clear_rest_flg = 1;
				}
				end_flg = 1;
				/* アンダーフロー発生 */
				return SNDRV_PCM_POS_XRUN;
			}
			if((d->desc->write_over_flg == 0) && (d->desc->timer_over_flg == 1)) {
				ALSA_KERN_LOG("%s(ch=%d) end_flg = 1, send_audio_message(3)\n", __func__, d->ch);
				d->desc->w_cursor = t_cursor;
				d->desc->clear_cursor = t_cursor;
					underflow_clear_rest_flg = 1;
				end_flg = 1;
				/* アンダーフロー発生 */
				return SNDRV_PCM_POS_XRUN;
			}
		}

		if(underflow_clear_rest_flg == 1){
			//もし無音を転送するならば、領域クリアが必要
		}

		if(d->desc->timer_over_flg) {
			while((ret == 0) && (end_addr >= (d->desc->send_cursor + size))) {
				ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
				if(ret != 0) {
//					ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);

					/* 他に適切な戻り値がない */
					return SNDRV_PCM_POS_XRUN;
				} else {
//					ALSA_KERN_LOG("%s(ch=%d) [Succses] send_audio_message\n", __func__, d->ch);
//					ALSA_KERN_LOG("%s(ch=%d) flg=%d, r=0x%08x, w=0x%08x, size=0x%x\n", __func__, d->ch, d->desc->write_over_flg, (unsigned int)d->desc->r_cursor, (unsigned int)d->desc->w_cursor, size);
//					ALSA_KERN_LOG("%s(ch=%d) flg=%d, s=0x%08x, t=0x%08x\n", __func__, d->ch, d->desc->timer_over_flg, (unsigned int)d->desc->send_cursor, (unsigned int)t_cursor, size);
					d->desc->send_cursor += size;
				}
			}
			if(ret == 0) {
				d->desc->timer_over_flg = 0;
				d->desc->send_cursor = d->desc->res->start;
			}
		}
		while((ret == 0) && (t_cursor >= (d->desc->send_cursor + size))) {
			ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
			if(ret != 0) {
//				ALSA_KERN_LOG("%s(ch=%d) [Error][ret=%d] send_audio_message\n", __func__, d->ch, ret);

				/* 他に適切な戻り値がない */
				return SNDRV_PCM_POS_XRUN;
			} else {
//				ALSA_KERN_LOG("%s(ch=%d) [Succses] send_audio_message\n", __func__, d->ch);
//				ALSA_KERN_LOG("%s(ch=%d) flg=%d, r=0x%08x, w=0x%08x, size=0x%x\n", __func__, d->ch, d->desc->write_over_flg, (unsigned int)d->desc->r_cursor, (unsigned int)d->desc->w_cursor, size);
//				ALSA_KERN_LOG("%s(ch=%d) flg=%d, s=0x%08x, t=0x%08x\n", __func__, d->ch, d->desc->timer_over_flg, (unsigned int)d->desc->send_cursor, (unsigned int)t_cursor, size);
				d->desc->send_cursor += size;
			}
		}
/*
		if((ret == 0) && (end_flg == 1)) {
			// End send message
			if(t_cursor > d->desc->send_cursor) {
				ret = gerda_playback_send_audio_message(substream, d->desc->send_cursor, size, buff_num);
				ALSA_KERN_LOG("%s(ch=%d) end_flg = 1, last send_audio_message\n", __func__, d->ch);
			}
		}
*/
		d->desc->t_cursor = t_cursor;
	}

	timeout_flg = gerda_playback_receive_audio_message(substream, GERDA_PCM_RECEIVE_FLAG_NONE);
	if((timeout_flg & GERDA_PCM_RECEIVE_FLAG_NONE) != 0){
		return -EINVAL;
	}

    /* 20170321 modified */
	if(pcm->device == 1){
		return d->desc->buf_pos;
	}else{
		return chip->timer_ops->pointer(substream);
	}
}

/* update write pointer (internal use) */
static int gerda_pcm_capture_update_ptr(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;

	SICCMessage_Audio_R msg;
	int ret = 0, cnt;
	int flag = 0;
	unsigned int latency, buff_num;
	unsigned long end_addr;

	ALSA_KERN_LOG("%s\n", __FUNCTION__);

	latency = CONFIG_LATENCY_ALIGNMENT( runtime->period_size * d->desc->byte_p_frame / CONFIG_CAP_ISC_LATENCY_PER_PERIOD ) ;
	buff_num	= runtime->hw.buffer_bytes_max / latency;
	end_addr = d->desc->res->start + (buff_num * latency);

	/* Update Write Pointer */
	for (cnt=0; cnt<1; cnt++) {
		memset(&msg, 0, sizeof(SICCMessage_Audio_R));
		ret = gerda_isc_receive_audio_message(d->desc->isc_ch.read, &msg, 0);
		if (ret < 0) {
			break;
		} else {
			ALSA_KERN_LOG("receive sucess2 ADR=%lx,SIZE=%lx,retry_cnt=%d\n", msg.ulDataAddr, msg.ulDataSize, cnt);
			if(msg.ulDataAddr == EICC_AUDIO_EOS_ADR) { /* EOS MESSAGE */
				/* #46305 EOS発行によるEOS受信以外で、EOS受信しても何もしない */
				if(d->desc->capture_eos_wait_flg == 1){
					d->desc->capture_eos_wait_flg = 0;
					ret = chip->timer_ops->stop(substream);
				}
				//ret..
				break;
			} else if(msg.ulDataAddr == EICC_AUDIO_CLR_ADR){
				/* #46305 capture時受信しないはずだが、他アドレス受信時は何もしない */
				break;
			} else if(msg.ulDataAddr == EICC_AUDIO_STP_ADR){
				/* #46305 capture時受信しないはずだが、他アドレス受信時は何もしない */
				break;
			} else if(msg.ulDataAddr == EICC_AUDIO_REQIN_ADR){
				/* do nothing. */
				break;
			} else {
				d->desc->w_cursor = msg.ulDataAddr - d->desc->res_phy->start + d->desc->res->start + msg.ulDataSize;
				if (end_addr <= d->desc->w_cursor) {
					d->desc->w_cursor -= end_addr - d->desc->res->start;
				}
#ifdef CAP_USE_OTHER_SEPARATE_PTR
				d->desc->w_cursor_for_cb += msg.ulDataSize / d->desc->byte_p_frame;
				if (d->desc->w_cursor_for_cb >= runtime->buffer_size) {
					d->desc->w_cursor_for_cb -= runtime->buffer_size;
				}
#endif
				flag = 1;
				break;
			}
//			ALSA_KERN_LOG("w_cursor=%lx / %x / %x\n", d->desc->w_cursor, d->desc->res->start, d->desc->res->end);
		}
	}

	if (flag == 0) {
		ALSA_KERN_LOG("%s(ch=%d) [Timeout][ret=%d] receive_audio_message\n", __func__, d->ch, ret);
		return -EBUSY;
	}

	return 0;
}

/* pointer callback for capture */
static snd_pcm_uframes_t gerda_pcm_capture_pointer(struct snd_pcm_substream *substream)
{
    struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
    struct snd_pcm_runtime *runtime = substream->runtime;
    struct gerda_pcm_dev *d = chip->device;
#ifdef CAP_USE_OTHER_SEPARATE_PTR
#else
	unsigned int current_ptr = 0;
	u32 pos;
#endif

    ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	/* get the current hardware pointer */
#ifdef CAP_USE_OTHER_SEPARATE_PTR
	if (d->desc->w_cursor_for_cb >= runtime->buffer_size) {
		/* オーバーフロー発生 */
		return SNDRV_PCM_POS_XRUN;
	}

	return d->desc->w_cursor_for_cb;
#else
	current_ptr = d->desc->w_cursor - d->desc->res->start;

    ALSA_KERN_LOG("%s(ptr=%x / %x)\n", __func__, current_ptr/d->desc->byte_p_frame, runtime->buffer_size);

	div_u64_rem((current_ptr / d->desc->byte_p_frame), runtime->buffer_size, &pos);
	return pos;
#endif
}

static int gerda_pcm_playback_last_wait(struct snd_pcm_substream *substream, int slp_flg)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;

	unsigned long timeout;
	int count;

	timeout = d->desc->wait_time; /* gerda_hrtimer_prepare()実行時に設定 */
	/* gerda_isc_receive_audio_message() wait count    */
	if(timeout){
		count = (GERDA_PCM_MAX_WAIT_TIME + timeout - 1) / timeout;
	}else{
		count = 0;
	}
	while(1) {
		if( (GERDA_PCM_DRAIN_NONE == d->desc->drain_wait_state) && (0 == d->desc->clr_wait_flg)) {
			break;
		}
		if (slp_flg == 1) {
			msleep(timeout);
		}
		else {
			mdelay(timeout);
		}

		if(count < 0) {
			chip->timer_ops->stop(substream);
			d->desc->drain_wait_state = GERDA_PCM_DRAIN_NONE;
			d->desc->clr_wait_flg = 0;
			ALSA_KERN_LOG("%s(ch=%d) [CountOUT][Timeout=%ldms] receive_audio_message\n", __func__, d->ch, timeout);
			return -1;
		}
		count--;
	}
	return 0;
}
static int gerda_pcm_capture_last_wait(struct snd_pcm_substream *substream)
{
	struct gerda_pcm_chip *chip = snd_pcm_substream_chip(substream);
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct gerda_pcm_dev *d = chip->device;

	unsigned long timeout;
	int count;

	timeout = d->desc->wait_time_capture; /* gerda_hrtimer_capture_prepare()実行時に設定 */
	/* gerda_isc_receive_audio_message() wait count    */
	if(timeout){
		count = (GERDA_PCM_MAX_WAIT_TIME + timeout - 1) / timeout;
	}else{
		count = 0;
	}
	while(1) {
		if(0 == d->desc->capture_eos_wait_flg) {
			break;
		}
		mdelay(timeout);

		if(count < 0) {
			d->desc->capture_eos_wait_flg = 0;
			chip->timer_ops->stop(substream);
			ALSA_KERN_LOG("%s(ch=%d) [CountOUT][Timeout=%ldms] receive_audio_message\n", __func__, d->ch, timeout);
			return -1;
		}
		count--;
	}
	return 0;
}




#if defined(CONFIG_SND_DEBUG) && defined(CONFIG_PROC_FS)
/*
 * proc interface
 */
static void print_formats(struct snd_gerda *gerda,
			  struct snd_info_buffer *buffer)
{
	int i;

	for (i = 0; i < SNDRV_PCM_FORMAT_LAST; i++) {
		if (gerda->pcm_hw.formats & (1ULL << i))
			snd_iprintf(buffer, " %s", snd_pcm_format_name(i));
	}
}

static void print_rates(struct snd_gerda *gerda,
			struct snd_info_buffer *buffer)
{
	static int rates[] = {
		8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 96000,
	};
	int i;

	if (gerda->pcm_hw.rates & SNDRV_PCM_RATE_CONTINUOUS)
		snd_iprintf(buffer, " continuous");
	if (gerda->pcm_hw.rates & SNDRV_PCM_RATE_KNOT)
		snd_iprintf(buffer, " knot");
	for (i = 0; i < ARRAY_SIZE(rates); i++)
		if (gerda->pcm_hw.rates & (1 << i))
			snd_iprintf(buffer, " %d", rates[i]);
}

#define get_gerda_int_ptr(gerda, ofs) \
	(unsigned int *)((char *)&((gerda)->pcm_hw) + (ofs))
#define get_gerda_ll_ptr(gerda, ofs) \
	(unsigned long long *)((char *)&((gerda)->pcm_hw) + (ofs))

struct gerda_hw_field {
	const char *name;
	const char *format;
	unsigned int offset;
	unsigned int size;
};

#define PLAYBACK_FIELD_ENTRY(item, fmt) {		   \
	.name = #item,				   \
	.format = fmt,				   \
	.offset = offsetof(struct snd_pcm_hardware, item), \
	.size = sizeof(gerda_pcm_playback_hw.item) }

static struct gerda_hw_field playback_fields[] = {
	PLAYBACK_FIELD_ENTRY(formats, "%#llx"),
	PLAYBACK_FIELD_ENTRY(rates, "%#x"),
	PLAYBACK_FIELD_ENTRY(rate_min, "%d"),
	PLAYBACK_FIELD_ENTRY(rate_max, "%d"),
	PLAYBACK_FIELD_ENTRY(channels_min, "%d"),
	PLAYBACK_FIELD_ENTRY(channels_max, "%d"),
	PLAYBACK_FIELD_ENTRY(buffer_bytes_max, "%ld"),
	PLAYBACK_FIELD_ENTRY(period_bytes_min, "%ld"),
	PLAYBACK_FIELD_ENTRY(period_bytes_max, "%ld"),
	PLAYBACK_FIELD_ENTRY(periods_min, "%d"),
	PLAYBACK_FIELD_ENTRY(periods_max, "%d"),
};

#define CAPTURE_FIELD_ENTRY(item, fmt) {		   \
	.name = #item,				   \
	.format = fmt,				   \
	.offset = offsetof(struct snd_pcm_hardware, item), \
	.size = sizeof(gerda_pcm_capture_hw.item) }

static struct gerda_hw_field capture_fields[] = {
	CAPTURE_FIELD_ENTRY(formats, "%#llx"),
	CAPTURE_FIELD_ENTRY(rates, "%#x"),
	CAPTURE_FIELD_ENTRY(rate_min, "%d"),
	CAPTURE_FIELD_ENTRY(rate_max, "%d"),
	CAPTURE_FIELD_ENTRY(channels_min, "%d"),
	CAPTURE_FIELD_ENTRY(channels_max, "%d"),
	CAPTURE_FIELD_ENTRY(buffer_bytes_max, "%ld"),
	CAPTURE_FIELD_ENTRY(period_bytes_min, "%ld"),
	CAPTURE_FIELD_ENTRY(period_bytes_max, "%ld"),
	CAPTURE_FIELD_ENTRY(periods_min, "%d"),
	CAPTURE_FIELD_ENTRY(periods_max, "%d"),
};


static void gerda_pcm_proc_read(struct snd_info_entry *entry,
			    struct snd_info_buffer *buffer)
{
	struct snd_gerda *gerda = entry->private_data;
	int i;

	if(gerda->play_devs){
		for (i = 0; i < ARRAY_SIZE(playback_fields); i++) {
			snd_iprintf(buffer, "%s ", playback_fields[i].name);
			if (playback_fields[i].size == sizeof(int))
				snd_iprintf(buffer, playback_fields[i].format,
					*get_gerda_int_ptr(gerda, playback_fields[i].offset));
			else
				snd_iprintf(buffer, playback_fields[i].format,
					*get_gerda_ll_ptr(gerda, playback_fields[i].offset));
			if (!strcmp(playback_fields[i].name, "formats"))
				print_formats(gerda, buffer);
			else if (!strcmp(playback_fields[i].name, "rates"))
				print_rates(gerda, buffer);
			snd_iprintf(buffer, "\n");
		}
	}
	else{
		for (i = 0; i < ARRAY_SIZE(capture_fields); i++) {
			snd_iprintf(buffer, "%s ", capture_fields[i].name);
			if (capture_fields[i].size == sizeof(int))
				snd_iprintf(buffer, capture_fields[i].format,
					*get_gerda_int_ptr(gerda, capture_fields[i].offset));
			else
				snd_iprintf(buffer, capture_fields[i].format,
					*get_gerda_ll_ptr(gerda, capture_fields[i].offset));
			if (!strcmp(capture_fields[i].name, "formats"))
				print_formats(gerda, buffer);
			else if (!strcmp(capture_fields[i].name, "rates"))
				print_rates(gerda, buffer);
			snd_iprintf(buffer, "\n");
		}
	}
}

static void gerda_pcm_proc_write(struct snd_info_entry *entry,
			     struct snd_info_buffer *buffer)
{
	struct snd_gerda *gerda = entry->private_data;
	char line[64];

	while (!snd_info_get_line(buffer, line, sizeof(line))) {
		char item[20];
		const char *ptr;
		unsigned long long val;
		int i;

		ptr = snd_info_get_str(item, line, sizeof(item));
		if(gerda->play_devs){
			for (i = 0; i < ARRAY_SIZE(playback_fields); i++) {
				if (!strcmp(item, playback_fields[i].name))
					break;
			}
			if (i >= ARRAY_SIZE(playback_fields))
				continue;
			snd_info_get_str(item, ptr, sizeof(item));
			if (kstrtoull(item, 0, &val))
				continue;
			if (playback_fields[i].size == sizeof(int))
				*get_gerda_int_ptr(gerda, playback_fields[i].offset) = val;
			else
				*get_gerda_ll_ptr(gerda, playback_fields[i].offset) = val;
		}
		else{
			for (i = 0; i < ARRAY_SIZE(capture_fields); i++) {
				if (!strcmp(item, capture_fields[i].name))
					break;
			}
			if (i >= ARRAY_SIZE(capture_fields))
				continue;
			snd_info_get_str(item, ptr, sizeof(item));
			if (kstrtoull(item, 0, &val))
				continue;
			if (capture_fields[i].size == sizeof(int))
				*get_gerda_int_ptr(gerda, capture_fields[i].offset) = val;
			else
				*get_gerda_ll_ptr(gerda, capture_fields[i].offset) = val;
		}
	}
}

static void gerda_pcm_proc_init(struct snd_gerda *chip)
{
	struct snd_info_entry *entry;
	char name[32];

	strcpy(name, GERDA_PCM_DEV_NAME);
#if defined(GERDA_PCM_SOUNDCARD_CD_4_3_1)
	if(chip->ch == GERDA_PCM_DEV_PLAYBACK_0){
		strcat(name, "_playback0");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_1){
		strcat(name, "_playback1");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_2){
		strcat(name, "_playback2");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_3){
		strcat(name, "_playback3");
	}
	else if(chip->ch == GERDA_PCM_DEV_CAPTURE_0){
		strcat(name, "_capture0");
	}
	else if(chip->ch == GERDA_PCM_DEV_CAPTURE_1){
		strcat(name, "_capture1");
	}
	else if(chip->ch == GERDA_PCM_DEV_CAPTURE_2){
		strcat(name, "_capture2");
	}
#elif defined(GERDA_PCM_SOUNDCARD_CD_5_2_1)
	if(chip->ch == GERDA_PCM_DEV_PLAYBACK_0){
		strcat(name, "_playback0");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_1){
		strcat(name, "_playback1");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_2){
		strcat(name, "_playback2");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_3){
		strcat(name, "_playback3");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_4){
		strcat(name, "_playback4");
	}
	else if(chip->ch == GERDA_PCM_DEV_CAPTURE_0){
		strcat(name, "_capture0");
	}
	else if(chip->ch == GERDA_PCM_DEV_CAPTURE_1){
		strcat(name, "_capture1");
	}
#elif defined(GERDA_PCM_SOUNDCARD_DEFAULT)
		if(chip->ch == GERDA_PCM_DEV_PLAYBACK_0){
		strcat(name, "_playback0");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_1){
		strcat(name, "_playback1");
	}
	else if(chip->ch == GERDA_PCM_DEV_PLAYBACK_2){
		strcat(name, "_playback2");
	}
	else if(chip->ch == GERDA_PCM_DEV_CAPTURE_0){
		strcat(name, "_capture0");
	}
	else if(chip->ch == GERDA_PCM_DEV_CAPTURE_1){
		strcat(name, "_capture1");
	}
#endif
	else{
		strcat(name, "_none");
	}

	if (!snd_card_proc_new(chip->card, name, &entry)) {
		snd_info_set_text_ops(entry, chip, gerda_pcm_proc_read);
		entry->c.text.write = gerda_pcm_proc_write;
		entry->mode |= S_IWUSR;
		entry->private_data = chip;
	}
}
#else
#define gerda_pcm_proc_init(x)
#endif /* CONFIG_SND_DEBUG && CONFIG_PROC_FS */

static int gerda_pcm_probe(struct platform_device *device)
{
	struct gerda_pcm_dev *d = *((struct gerda_pcm_dev **)device->dev.platform_data);
	struct snd_card *card = NULL;
	struct snd_gerda gerda;
	struct gerda_pcm_chip *chip = NULL;
	struct snd_pcm *pcm = NULL;
	int play_devs, cap_devs;
	int err, i;

	ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	//save the pointer of platform device
	d->plat_dev = device;

	if (down_interruptible(&d->sem_dev)) {
		PRINTF_WARN("cannot down semaphore.\n");
		return 0;
	}

	//1) create sound 'card'
	for (i = 0; i < SNDRV_CARDS; i++) {
		d->card_index = SNDRV_DEFAULT_IDX1;
		memset(d->card_xid, 0, sizeof(d->card_xid));
		snprintf(d->card_xid, sizeof(d->card_xid) - 1, "%s%d", "gerda", d->ch);

		//create 'card'
		err = snd_card_create(d->card_index, d->card_xid, THIS_MODULE, 0, &card);
		if (err < 0) {
			//try next id
			continue;
		}
		break;
	}
	if (i == SNDRV_CARDS) {
		PRINTF_WARN("cannot create sound card.\n");
		err = -ENOENT;
		goto err_out1;
	}

	//2) create sound 'chip'
	chip = kzalloc(sizeof(struct gerda_pcm_chip), GFP_KERNEL);
	if (chip == NULL) {
		PRINTF_WARN("cannot allocate chip %d.\n", d->ch);
		err = -ENOENT;
		goto err_out2;
	}

	//link chip -> card, card -> chip, chip -> device
	chip->card = card;
	card->private_data = chip;
	chip->device = d;

	//set driver ID and name
	snprintf(card->driver, sizeof(card->driver) - 1, "Gerda PCM");
	snprintf(card->shortname, sizeof(card->shortname) - 1, "Panasonic %s", GERDA_PCM_DEV_NAME);
	snprintf(card->longname, sizeof(card->longname) - 1, "Panasonic %s Sound Card", GERDA_PCM_DEV_NAME);

	//3) register pcm playback/capture interfaces
	play_devs = 0;
	cap_devs = 0;
	switch(d->ch) {
#if defined(GERDA_PCM_SOUNDCARD_CD_4_3_1)
	case GERDA_PCM_DEV_PLAYBACK_0:
	case GERDA_PCM_DEV_PLAYBACK_1:
	case GERDA_PCM_DEV_PLAYBACK_2:
	case GERDA_PCM_DEV_PLAYBACK_3:
		play_devs = 1;
		break;
	case GERDA_PCM_DEV_CAPTURE_0:
	case GERDA_PCM_DEV_CAPTURE_1:
	case GERDA_PCM_DEV_CAPTURE_2:
		cap_devs = 1;
		break;
#elif defined(GERDA_PCM_SOUNDCARD_CD_5_2_1)
	case GERDA_PCM_DEV_PLAYBACK_0:
	case GERDA_PCM_DEV_PLAYBACK_1:
	case GERDA_PCM_DEV_PLAYBACK_2:
	case GERDA_PCM_DEV_PLAYBACK_3:
	case GERDA_PCM_DEV_PLAYBACK_4:
		play_devs = 1;
		break;
	case GERDA_PCM_DEV_CAPTURE_0:
	case GERDA_PCM_DEV_CAPTURE_1:
		cap_devs = 1;
		break;
#elif defined(GERDA_PCM_SOUNDCARD_DEFAULT)
	case GERDA_PCM_DEV_PLAYBACK_0:
	case GERDA_PCM_DEV_PLAYBACK_1:
	case GERDA_PCM_DEV_PLAYBACK_2:
		play_devs = 1;
		break;
	case GERDA_PCM_DEV_CAPTURE_0:
	case GERDA_PCM_DEV_CAPTURE_1:
		cap_devs = 1;
		break;
#endif
	default:
		PRINTF_WARN("unknown pcm device %d.\n", d->ch);
		err = -ENOENT;
		goto err_out3;
	}

	/* check direction */
	if(((play_devs == 0) && (cap_devs == 0)) || 
		(play_devs != 0) && (cap_devs != 0))
	{
		PRINTF_WARN("cannot create pcm interfaces %d.\n", d->ch);
		err = -ENOENT;
		goto err_out3;
	}
	for(i = 0;i < GERDA_PCM_PCM_NUM;i ++)
	{
		err = snd_pcm_new(card, "", i, play_devs, cap_devs, &pcm);
		if (err < 0) {
			PRINTF_WARN("cannot create pcm interfaces %d.\n", d->ch);
			err = -ENOENT;
			for(i -= 1;i >= 0;i --)
			{
				/* need pcm free? */
			}
			goto err_out3;
		}
		
		//link pcm -> chip, chip -> pcm
		pcm->private_data = chip;
		chip->pcm[i] = pcm;
		
		//set pcm name
		strcpy(pcm->name, GERDA_PCM_DEV_NAME);
		strcat(pcm->name, " pcm");
		//set pcm operations
		if (play_devs) {
			snd_pcm_set_ops(pcm, SNDRV_PCM_STREAM_PLAYBACK, &gerda_pcm_playback_ops);
		}
		else if (cap_devs) {
			snd_pcm_set_ops(pcm, SNDRV_PCM_STREAM_CAPTURE, &gerda_pcm_capture_ops);
		}
		else{
			/* block in "check direction", so should not come here */
		}
	}
	d->chip = chip;
	if (play_devs) {
		gerda.card = card;
		gerda.pcm_hw = gerda_pcm_playback_hw;
		gerda.ch = d->ch;
		gerda.play_devs = 1;
		gerda.cap_devs = 0;
	}
	else if (cap_devs) {
		gerda.card = card;
		gerda.pcm_hw = gerda_pcm_capture_hw;
		gerda.ch = d->ch;
		gerda.play_devs = 0;
		gerda.cap_devs = 1;
	}
	else{
		/* block in "check direction", so should not come here */
	}

	/* debug infomation proc out */
	gerda_pcm_proc_init(&gerda);

	//finally, register sound card
	err = snd_card_register(card);
	if (err < 0) {
		//cannot register sound card
		PRINTF_WARN("cannot register sound card %d.\n", d->ch);
		err = -ENOENT;
		goto err_out3;
	}

	PRINTF_NOTE("probe pcm dev-%d(card:%d), name pcm(%s) card(%s)\n", device->id, d->ch, pcm->name, card->longname);

	up(&d->sem_dev);

	return 0;

err_out3:
	if (chip) {
		kfree(chip);
		chip = NULL;
	}

err_out2:
	if (card) {
		snd_card_free(card);
		card = NULL;
	}

err_out1:
	up(&d->sem_dev);

	return 0;
}

static int gerda_pcm_remove(struct platform_device *device)
{
	struct gerda_pcm_dev *d = *((struct gerda_pcm_dev **)device->dev.platform_data);

	ALSA_KERN_LOG("%s(ch=%d)\n", __func__, d->ch);

	if (d->chip) {
		if (d->chip->card) {
			snd_card_free(d->chip->card);
			d->chip->card = NULL;
		}
		kfree(d->chip);
		d->chip = NULL;
	}

	return 0;
}

static int __init gerda_pcm_init_module(void)
{
	int err, i;
	struct gerda_pcm_dev *dev;
	struct platform_device *plat_dev = NULL;

	ALSA_KERN_LOG("%s\n", __func__);

	/* initialize process */
	//allocate device info
	gerda_pcm_devices = kzalloc(GERDA_PCM_DEV_NUM * sizeof(struct gerda_pcm_dev), GFP_KERNEL);
	if (gerda_pcm_devices == NULL) {
		PRINTF_WARN("failed to kmalloc pcm_devices.\n");
		err = -ENOMEM;
		goto err_out1;
	}

	for (i = 0; i < GERDA_PCM_DEV_NUM; i++) {
		dev = &gerda_pcm_devices[i];

		dev->ch = i;
		dev->desc = &gerda_pcm[i];

		//initialize semaphore, spinlock, wait_queue
		sema_init(&dev->sem_dev, 1);
		gerda_pcm_open_device[i] = 0;
	}

	/* register devices of gerda_pcm for platform bus */
	for (i = 0; i < GERDA_PCM_DEV_NUM; i++) {
		dev = &gerda_pcm_devices[i];
		plat_dev = platform_device_alloc(GERDA_PCM_DEV_NAME, i);

		if (plat_dev == NULL) {
			PRINTF_WARN("ch%d: platform_device_alloc() failed.\n", dev->ch);
			err = -ENOMEM;
			goto err_out5;
		}

		gerda_pcm_plat_devs[i] = plat_dev;

		//device info
		//platform_device_add_resources(plat_dev, dev->desc->res_regs, dev->desc->n_res_regs);
		platform_device_add_data(plat_dev, &dev, sizeof(struct gerda_pcm_dev **));
		err = platform_device_add(plat_dev);
		if (err < 0) {
			PRINTF_WARN("platform_device_add() failed.\n");
			goto err_out5;
		}
	}

		//register the driver of gerda_pcm for platform bus
	gerda_pcm_plat_driver.driver.name = GERDA_PCM_DEV_NAME;
	err = platform_driver_register(&gerda_pcm_plat_driver);
	if (err < 0) {
		PRINTF_WARN("platform_driver_register() failed.\n");
		goto err_out5;
	}

	return 0;

err_out5:
	for (i = 0; i < GERDA_PCM_DEV_NUM; i++) {
		platform_device_del(gerda_pcm_plat_devs[i]);
		gerda_pcm_plat_devs[i] = NULL;
	}

err_out2:
	kfree(gerda_pcm_devices);
	gerda_pcm_devices = NULL;

err_out1:
        return err;
}

static void __exit gerda_pcm_exit_module(void)
{
	int i;

	ALSA_KERN_LOG("%s\n", __func__);

	/* finalize process */
	for (i = 0; i < GERDA_PCM_DEV_NUM; i++)
	{
		platform_device_del(gerda_pcm_plat_devs[i]);
		gerda_pcm_plat_devs[i] = NULL;
	}

	platform_driver_unregister(&gerda_pcm_plat_driver);

	return /* 0 */;
}

module_init(gerda_pcm_init_module);
module_exit(gerda_pcm_exit_module);
