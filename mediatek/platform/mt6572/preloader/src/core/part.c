/* Copyright Statement:
 *
 * This software/firmware and related documentation ("MediaTek Software") are
 * protected under relevant copyright laws. The information contained herein is
 * confidential and proprietary to MediaTek Inc. and/or its licensors. Without
 * the prior written permission of MediaTek inc. and/or its licensors, any
 * reproduction, modification, use or disclosure of MediaTek Software, and
 * information contained herein, in whole or in part, shall be strictly
 * prohibited.
 *
 * MediaTek Inc. (C) 2010. All rights reserved.
 *
 * BY OPENING THIS FILE, RECEIVER HEREBY UNEQUIVOCALLY ACKNOWLEDGES AND AGREES
 * THAT THE SOFTWARE/FIRMWARE AND ITS DOCUMENTATIONS ("MEDIATEK SOFTWARE")
 * RECEIVED FROM MEDIATEK AND/OR ITS REPRESENTATIVES ARE PROVIDED TO RECEIVER
 * ON AN "AS-IS" BASIS ONLY. MEDIATEK EXPRESSLY DISCLAIMS ANY AND ALL
 * WARRANTIES, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE OR
 * NONINFRINGEMENT. NEITHER DOES MEDIATEK PROVIDE ANY WARRANTY WHATSOEVER WITH
 * RESPECT TO THE SOFTWARE OF ANY THIRD PARTY WHICH MAY BE USED BY,
 * INCORPORATED IN, OR SUPPLIED WITH THE MEDIATEK SOFTWARE, AND RECEIVER AGREES
 * TO LOOK ONLY TO SUCH THIRD PARTY FOR ANY WARRANTY CLAIM RELATING THERETO.
 * RECEIVER EXPRESSLY ACKNOWLEDGES THAT IT IS RECEIVER'S SOLE RESPONSIBILITY TO
 * OBTAIN FROM ANY THIRD PARTY ALL PROPER LICENSES CONTAINED IN MEDIATEK
 * SOFTWARE. MEDIATEK SHALL ALSO NOT BE RESPONSIBLE FOR ANY MEDIATEK SOFTWARE
 * RELEASES MADE TO RECEIVER'S SPECIFICATION OR TO CONFORM TO A PARTICULAR
 * STANDARD OR OPEN FORUM. RECEIVER'S SOLE AND EXCLUSIVE REMEDY AND MEDIATEK'S
 * ENTIRE AND CUMULATIVE LIABILITY WITH RESPECT TO THE MEDIATEK SOFTWARE
 * RELEASED HEREUNDER WILL BE, AT MEDIATEK'S OPTION, TO REVISE OR REPLACE THE
 * MEDIATEK SOFTWARE AT ISSUE, OR REFUND ANY SOFTWARE LICENSE FEES OR SERVICE
 * CHARGE PAID BY RECEIVER TO MEDIATEK FOR SUCH MEDIATEK SOFTWARE AT ISSUE.
 *
 * The following software/firmware and/or related documentation ("MediaTek
 * Software") have been modified by MediaTek Inc. All revisions are subject to
 * any receiver's applicable license agreements with MediaTek Inc.
 */

#include "typedefs.h"
#include "platform.h"
#include "blkdev.h"
#include "part.h"
#include "gfh.h"

#if CFG_PMT_SUPPORT
#include "pmt.h"
#endif
#ifdef J72_Z1_GPT
#include "../../../gpt/gpt.h"
#endif

#define MOD "PART"

#define TO_BLKS_ALIGN(size, blksz)  (((size) + (blksz) - 1) / (blksz))

typedef union {
    part_hdr_t      part_hdr;
    gfh_file_info_t file_info_hdr;
} img_hdr_t;

#ifdef J72_Z1_GPT
enum {
    GPT_SECCFG,
    GPT_SECRO,
    GPT_LK,
};

static struct mt6572_gpt_part gpt_parts[] = {
    { PART_SECURE "|seccfg" },
    { PART_SECSTATIC "|secro|sec_ro" },
    { PART_UBOOT "|lk" },
    { PART_BOOTIMG "|boot" },
    { PART_RECOVERY },
    { PART_MISC "|para" },
    { PART_PRO_INFO "|proinfo" },
    { PART_NVRAM },
    { PART_PROTECT_F "|protect1" },
    { PART_PROTECT_S "|protect2" },
    { PART_LOGO },
    { PART_EXPDB "|apanic" },
    { PART_ANDSYSIMG "|system|android" },
    { PART_CACHE },
    { PART_USER "|userdata|usrdata" },
};

static enum mt6572_gpt_status gpt_status;
static part_t gpt_partition;
static u32 gpt_user_start;
extern u32 mmc_boot1_sectors(void);

static int gpt_read_sector(void *device, unsigned int lba, void *buffer)
{
    return blkdev_bread(device, gpt_user_start + lba, 1, buffer);
}

static int gpt_at(const struct mt6572_gpt_part *part, u32 offset, u32 size)
{
    return part->blocks >= size / MT6572_GPT_SECTOR_SIZE &&
        gpt_user_start + part->first_lba == offset / MT6572_GPT_SECTOR_SIZE;
}

static enum mt6572_gpt_status part_init_gpt(blkdev_t *bdev)
{
    enum mt6572_gpt_status status;

    if (bdev->blksz != MT6572_GPT_SECTOR_SIZE ||
        bdev->blks > ~0U - bdev->offset)
        return MT6572_GPT_INVALID;

    gpt_user_start = bdev->offset;
    status = mt6572_gpt_scan(bdev->blks, gpt_read_sector, bdev, gpt_parts,
                            sizeof(gpt_parts) / sizeof(gpt_parts[0]), bdev->blkbuf);
    if (status != MT6572_GPT_VALID)
        return status;

    /* Security firmware reads these partitions using the ROM_INFO offsets. */
    if (!mmc_boot1_sectors() ||
        !gpt_at(&gpt_parts[GPT_SECCFG], PART_OFFSET_SECCFG, PART_SIZE_SECCFG) ||
        !gpt_at(&gpt_parts[GPT_SECRO], PART_OFFSET_SEC_RO_GPT, PART_SIZE_SEC_RO) ||
        gpt_parts[GPT_LK].blocks < 2)
        return MT6572_GPT_INVALID;

    return MT6572_GPT_VALID;
}

static part_t *part_get_gpt(char *name)
{
    unsigned int i, length;
    u32 start = 0, blocks = 0;
    const char *alias;

    if (!strcmp(name, PART_PRELOADER)) {
        blocks = mmc_boot1_sectors();
    } else {
        for (i = 0; i < sizeof(gpt_parts) / sizeof(gpt_parts[0]); i++) {
            alias = gpt_parts[i].names;
            for (length = 0; alias[length] && alias[length] != '|'; length++)
                ;
            if (!strncmp(name, alias, length) && !name[length]) {
                start = gpt_user_start + gpt_parts[i].first_lba;
                blocks = gpt_parts[i].blocks;
                break;
            }
        }
    }

    if (!blocks)
        return NULL;
    gpt_partition.name = (unsigned char *)name;
    gpt_partition.startblk = start;
    gpt_partition.blks = blocks;
    gpt_partition.size = (u64)blocks * MT6572_GPT_SECTOR_SIZE;
    return &gpt_partition;
}
#endif

int part_init(void)
{
    blkdev_t *bdev;
    part_t *part;
    u32 erasesz;
    unsigned long lastblk;

    #ifdef PL_PROFILING
    u32 profiling_time;
    profiling_time = 0;
    #endif

    cust_part_init();

    bdev = blkdev_get(CFG_BOOT_DEV);
    part = cust_part_tbl();

    if (!bdev || !part)
        return -1;

#ifdef J72_Z1_GPT
    gpt_status = part_init_gpt(bdev);
    if (gpt_status == MT6572_GPT_INVALID) {
        print("[PART] Invalid GPT\n");
        return -1;
    }
    if (gpt_status == MT6572_GPT_VALID) {
        print("[PART] GPT\n");
        return 0;
    }
#endif
    erasesz = bdev->blksz;

    part->blks = TO_BLKS_ALIGN(part->size, erasesz);
    lastblk    = part->startblk + part->blks;

    while (1) {
        part++;
        if (!part->name)
            break;
        if (part->startblk == 0)
            part->startblk = lastblk;
        part->blks = TO_BLKS_ALIGN(part->size, erasesz);
        lastblk = part->startblk + part->blks;
    }
#if CFG_PMT_SUPPORT
    #ifdef PL_PROFILING
    profiling_time = get_timer(0);
    #endif
    pmt_init();

    #ifdef PL_PROFILING
    printf("#T#pmt_init=%d\n", get_timer(profiling_time));
    #endif
#endif
    return 0;
}

part_t *part_get(char *name)
{
    int index = 0;
    part_t *part = cust_part_tbl();

#ifdef J72_Z1_GPT
    if (gpt_status == MT6572_GPT_INVALID)
        return NULL;
    if (gpt_status == MT6572_GPT_VALID)
        return part_get_gpt(name);
#endif

    while (part->name && index < PART_MAX_COUNT) {
        if (!strcmp(name, part->name)) {
        #if CFG_PMT_SUPPORT
            return pmt_get_part(part, index);
        #else
            return part;
        #endif
        }
        part++; index++;
    }
    return NULL;
}

int part_load(blkdev_t *bdev, part_t *part, u32 *addr, u32 offset, u32 size)
{
    int ret;
#ifdef DUMMY_AP_BOOTLOADER
    static img_hdr_t *hdr = (img_hdr_t*)(BOOT_ARGUMENT_ADDR + BOOT_ARGUMENT_MAX_SIZE);
#else
    img_hdr_t *hdr = (img_hdr_t*)COMMON_BUFFER_ADDR;
#endif
    part_hdr_t *part_hdr = &hdr->part_hdr;
    gfh_file_info_t *file_info_hdr = &hdr->file_info_hdr;

    /* specify the read offset */
    u64 src = (u64)part->startblk * bdev->blksz + offset;
    u32 dsize = 0, maddr = 0;
    u32 ms;

#ifdef J72_Z1_GPT
    if (gpt_status == MT6572_GPT_VALID &&
        (u64)offset + sizeof(img_hdr_t) > part->size)
        return -1;
#endif
    /* retrieve partition header. */
    if (blkdev_read(bdev, src, sizeof(img_hdr_t), (u8*)hdr) != 0) {
        print("[%s] bdev(%d) read error (%s)\n", MOD, bdev->type, part->name);
        return -1;
    }

    if (part_hdr->info.magic == PART_MAGIC) {

        /* load image with partition header */
        part_hdr->info.name[31] = '\0';

        print("[%s] Image with part header\n", MOD);
        print("[%s] name : %s\n", MOD, part_hdr->info.name);
        print("[%s] addr : %xh\n", MOD, part_hdr->info.maddr);
        print("[%s] size : %d\n", MOD, part_hdr->info.dsize);
        print("[%s] magic: %xh\n", MOD, part_hdr->info.magic);

        maddr = part_hdr->info.maddr;
        dsize = part_hdr->info.dsize;
#ifdef J72_Z1_GPT
        if (gpt_status == MT6572_GPT_VALID &&
            (u64)offset + sizeof(part_hdr_t) + dsize > part->size)
            return -1;
#endif
        src += sizeof(part_hdr_t);
#ifdef DUMMY_AP_BOOTLOADER
        print("[%s] hdr at 0x%x, 0x%x\n", MOD, hdr);
        //step forward 1 of sizeof(part_hdr_t)
        hdr = hdr + 1;
#endif

#if 0
    } else if ((file_info_hdr->m_gfh_hdr.m_type == GFH_FILE_INFO) &&
        (GFH_GET_MAGIC(file_info_hdr->m_gfh_hdr.m_magic_ver) == GFH_HDR_MAGIC)) {

        /* load image with GFH header */
        print("[%s] Image with GFH header\n", MOD);
        print("[%s] name : %s\n", MOD, file_info_hdr->m_id);
        print("[%s] addr : %xh\n", MOD, file_info_hdr->m_load_addr);
        print("[%s] size : %d\n", MOD, file_info_hdr->m_file_len);
        print("[%s] magic: %xh\n", MOD, file_info_hdr->m_gfh_hdr.m_magic_ver);

        maddr = file_info_hdr->m_load_addr;
        dsize = file_info_hdr->m_file_len;
        src += file_info_hdr->m_content_offset;
#endif
    } else {
#ifdef SLT_BOOTLOADER
        /* load full partition */
        maddr = *addr;
        dsize = part->size;

        print("[%s] Image without header\n", MOD);
        print("[%s] name : %s\n", MOD, part->name);
        print("[%s] addr : %xh\n", MOD, maddr);
        print("[%s] size : %d\n", MOD, part->size);
        print("[%s] magic: %xh\n", MOD, 0xFFFFFFFF);
#else
        print("[%s] <ASSERT> %s image doesn't exist\n", MOD, part->name);
        return -1;
#endif
    }

    if (*addr != PART_HEADER_MEMADDR)
        maddr = *addr;

    ms = get_timer(0);
    if (0 == (ret = blkdev_read(bdev, src, dsize, (u8*)maddr)))
        *addr = maddr;
    ms = get_timer(ms);

    print("\n[%s] load \"%s\" from 0x%llx (dev) to 0x%x (mem) [%s]\n", MOD,
        part->name, src, maddr, (ret == 0) ? "SUCCESS" : "FAILED");
    print("[%s] load speed: %dKB/s, %d bytes, %dms\n", MOD,
        ms ? ((dsize / ms) * 1000) / 1024 : 0, dsize, ms);

    return ret;
}

void part_dump(void)
{
    blkdev_t *bdev;
    part_t *part;
    u32 blksz;
    u64 start, end;

    bdev = blkdev_get(CFG_BOOT_DEV);
    part = cust_part_tbl();
    blksz = bdev->blksz;

    print("\n[%s] blksz: %dB\n", MOD, blksz);
    while (part->name) {
        start = (u64)part->startblk * blksz;
        end = (u64)(part->startblk + part->blks) * blksz - 1;
        print("[%s] [0x%llx-0x%llx] \"%s\" (%d blocks) \n", MOD, start, end,
            part->name, part->blks);
        part++;
    }
}
