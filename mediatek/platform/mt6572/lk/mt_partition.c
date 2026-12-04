#include <mt_partition.h>
#include <stdint.h>
#include <platform/errno.h>
#include "pmt.h"
#include <target.h>
#ifdef JIABO_Z1_GPT
#include <debug.h>
#include <platform/env.h>
#include "../gpt/gpt.h"
#endif

#define DBGMSG(...)
#define ERRMSG(...)
#ifdef MTK_EMMC_SUPPORT
#define PMT 1
#else
#define PMT 1
#endif

static part_dev_t *mt_part_dev;
extern void part_init_pmt(unsigned long totalblks,part_dev_t *dev);

//static 
extern part_t partition_layout[];
static uchar *mt_part_buf;

#ifdef MTK_EMMC_SUPPORT
void mt_part_dump(void)
{
    part_t *part = &partition_layout[0];

#ifdef JIABO_Z1_GPT
    if (mt_part_using_gpt())
        return; /* Validated GPT entries were logged during registration. */
#endif
    
    printf("\nPart Info from compiler.(1blk=%dB):\n", BLK_SIZE);
    printf("\nPart Info.(1blk=%dB):\n", BLK_SIZE);
    while (part->name) {
    	 printf("[0x%016llx-0x%016llx] (%.8ld blocks): \"%s\"\n", 
               (u64)part->startblk * BLK_SIZE, 
              (u64)(part->startblk + part->blknum) * BLK_SIZE - 1, 
			   				part->blknum, part->name);
        part++;
    }
    printf("\n");
}
#else
void mt_part_dump(void)
{
    part_t *part = &partition_layout[0];
    
    printf("\nPart Info from compiler.(1blk=%dB):\n", BLK_SIZE);
    printf("\nPart Info.(1blk=%dB):\n", BLK_SIZE);
    while (part->name) {
        printf("[0x%.8x-0x%.8x] (%.8ld blocks): \"%s\"\n", 
               part->startblk * BLK_SIZE, 
              (part->startblk + part->blknum) * BLK_SIZE - 1, 
			   part->blknum, part->name);
        part++;
    }
    printf("\n");
}
#endif
void mt_part_init(unsigned long totalblks)
{
    part_t *part = &partition_layout[0];
    unsigned long lastblk;

 //   mt_part_buf = (uchar*)malloc(BLK_SIZE * 2);
 //   printf("[mt_part_init]malloc %d : %x\n",(BLK_SIZE * 2),mt_part_buf);
    if (!totalblks) return;

    /* updater the number of blks of first part. */
    if (totalblks <= part->blknum)
        part->blknum = totalblks;

    totalblks -= part->blknum;
    lastblk = part->startblk + part->blknum;

    while(totalblks) {
        part++;
        if (!part->name)
            break;

        if (part->flags & PART_FLAG_LEFT || totalblks <= part->blknum)
            part->blknum = totalblks;

        part->startblk = lastblk;
        totalblks -= part->blknum;
        lastblk = part->startblk + part->blknum;;
    }
}

#ifdef PMT
part_t tempart;
pt_resident lastest_part[PART_MAX_COUNT];
#endif

#ifdef JIABO_Z1_GPT
/* Keep the stock fastboot indices. These aliases are labels on disk only. */
enum {
    GPT_PRELOADER = 0,
    GPT_SECCFG = 7,
    GPT_LK,
    GPT_BOOT,
    GPT_RECOVERY,
    GPT_SECRO,
    GPT_MISC,
    GPT_LOGO,
};

static struct mt6572_gpt_part gpt_parts[] = {
    [3] = { "proinfo|pro_info" },
    [4] = { "nvram" },
    [5] = { "protect1|protect_f" },
    [6] = { "protect2|protect_s" },
    [GPT_SECCFG] = { "seccfg|secure" },
    [GPT_LK] = { "lk|uboot" },
    [GPT_BOOT] = { "boot|bootimg" },
    [GPT_RECOVERY] = { "recovery" },
    [GPT_SECRO] = { "secro|sec_ro|secstatic" },
    [GPT_MISC] = { "misc|para" },
    [GPT_LOGO] = { "logo" },
    [14] = { "expdb|apanic" },
    [15] = { "system|android|andsysimg" },
    [16] = { "cache" },
    [17] = { "userdata|usrdata|user" },
};
static unsigned char gpt_sector[MT6572_GPT_SECTOR_SIZE] __ALIGNED(64);
static struct mt6572_gpt_entry gpt_entries[MT6572_GPT_MAX_ENTRIES];
static unsigned int gpt_entry_count;
static int gpt_active;

extern int g_user_virt_addr;

int mt_part_using_gpt(void)
{
    return gpt_active;
}

static enum mt6572_gpt_status mt_part_init_gpt(part_dev_t *dev)
{
    unsigned int user_start, boot1_blocks, i;
    enum mt6572_gpt_status status;

    if (dev->blkdev->blksz != MT6572_GPT_SECTOR_SIZE)
        return MT6572_GPT_INVALID;
    status = mt6572_gpt_scan_entries(dev->blkdev->lba, mmc_read_user_sector, dev,
                                    gpt_parts, sizeof(gpt_parts) / sizeof(gpt_parts[0]),
                                    gpt_sector, gpt_entries, &gpt_entry_count);
    if (status != MT6572_GPT_VALID)
        return status;

    boot1_blocks = mmc_boot1_sectors();
    if (!boot1_blocks || g_user_virt_addr <= 0 ||
        (g_user_virt_addr & (BLK_SIZE - 1)) ||
        (unsigned int)g_user_virt_addr >= PART_OFFSET_SECCFG)
        return MT6572_GPT_INVALID;
    user_start = g_user_virt_addr / BLK_SIZE;

    /* Match the virtual security addresses stored in the GPT preloader. */
    if (dev->blkdev->lba > ~0U - user_start ||
        gpt_parts[GPT_SECCFG].first_lba != PART_OFFSET_SECCFG / BLK_SIZE - user_start ||
        gpt_parts[GPT_SECCFG].blocks != PART_BLKS_SECURE ||
        gpt_parts[GPT_SECRO].first_lba != PART_OFFSET_SEC_RO_GPT / BLK_SIZE - user_start ||
        gpt_parts[GPT_SECRO].blocks != PART_BLKS_SECSTATIC ||
        gpt_parts[GPT_LK].blocks < PART_BLKS_UBOOT ||
        gpt_parts[GPT_BOOT].blocks < PART_BLKS_BOOTIMG ||
        gpt_parts[GPT_RECOVERY].blocks < PART_BLKS_RECOVERY ||
        gpt_parts[GPT_MISC].blocks < BLK_NUM(CFG_ENV_OFFSET + CFG_ENV_SIZE) ||
        gpt_parts[GPT_LOGO].blocks < PART_BLKS_LOGO)
        return MT6572_GPT_INVALID;

    /* ROM-info reads still use hardware BOOT1 at virtual address zero. */
    lastest_part[GPT_PRELOADER].size = (u64)boot1_blocks * BLK_SIZE;
    for (i = 1; i < sizeof(gpt_parts) / sizeof(gpt_parts[0]); i++) {
        const struct mt6572_gpt_part *p = &gpt_parts[i];

        if (!p->blocks)
            continue;
        lastest_part[i].offset = (u64)(user_start + p->first_lba) * BLK_SIZE;
        lastest_part[i].size = (u64)p->blocks * BLK_SIZE;
        printf("[GPT] %s USER start=0x%x blocks=0x%x\n",
               g_part_name_map[i].fb_name, p->first_lba, p->blocks);
    }
    gpt_active = 1;
    return MT6572_GPT_VALID;
}
#endif

part_t* mt_part_get_partition(char *name)
{
	int index=0;
	printf ("[%s] %s\n", __FUNCTION__, name);
    part_t *part = &partition_layout[0];
	
	while (part->name)
	{
		if (!strcmp (name, part->name))
		{
#ifdef PMT
#ifdef JIABO_Z1_GPT
		if (gpt_active && !lastest_part[index].size)
		    return NULL;
#endif
		tempart.name=part->name;
		//when download get partitin used new,orther wise used latest
		{
			tempart.startblk = BLK_NUM(lastest_part[index].offset);
			tempart.blknum=BLK_NUM(lastest_part[index].size);
		}
		tempart.flags=part->flags;
		printf ("[%s] %x\n", __FUNCTION__, tempart.startblk);
		return &tempart;
#endif
		return part;
		}
		index++;
		part++;
	}
    return NULL;
}
#ifdef MTK_EMMC_SUPPORT
int mt_part_generic_read(part_dev_t *dev, u64 src, uchar *dst, int size)
{
    int dev_id = dev->id;
    uchar *buf = &mt_part_buf[0];
    block_dev_desc_t *blkdev = dev->blkdev;
		u64 end, part_start, part_end, part_len, aligned_start, aligned_end;
    ulong blknr, blkcnt;

	if (!blkdev) {
        ERRMSG("No block device registered\n");
        return -ENODEV;
	}

	if (size == 0) 
		return 0;

	end = src + size;
	
	part_start    = src &  ((u64)BLK_SIZE - 1);
	part_end      = end &  ((u64)BLK_SIZE - 1);
	aligned_start = src & ~((u64)BLK_SIZE - 1);
	aligned_end   = end & ~((u64)BLK_SIZE - 1);
 
	if (part_start) {
	    blknr = aligned_start >> BLK_BITS;	
		part_len = BLK_SIZE - part_start;
		if(part_len>size)
		{
			part_len = size;
		}
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
			return -EIO;
		memcpy(dst, buf + part_start, part_len);
		dst += part_len;
        src += part_len;
    }
    
	aligned_start = src & ~((u64)BLK_SIZE - 1);
	blknr  = aligned_start >> BLK_BITS;
	blkcnt = (aligned_end - aligned_start) >> BLK_BITS;
	
	if(blkcnt!=0)
	{
		if ((blkdev->block_read(dev_id, blknr, blkcnt, (unsigned long *)(dst))) != blkcnt)
			return -EIO;
	}
    src += (blkcnt << BLK_BITS);
    dst += (blkcnt << BLK_BITS);

	if (part_end && src < end) {
	    blknr = aligned_end >> BLK_BITS;	
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
			return -EIO;
		memcpy(dst, buf, part_end);
	}
	return size;
}

static int mt_part_generic_write(part_dev_t *dev, uchar *src, u64 dst, int size)
{
    int dev_id = dev->id;
    uchar *buf = &mt_part_buf[0];
    block_dev_desc_t *blkdev = dev->blkdev;
		u64 end, part_start, part_end, part_len, aligned_start, aligned_end;
    ulong blknr, blkcnt;

	if (!blkdev) {
        ERRMSG("No block device registered\n");
        return -ENODEV;
	}

	if (size == 0) 
		return 0;

	end = dst + size;
	
	part_start    = dst &  ((u64)BLK_SIZE - 1);
	part_end      = end &  ((u64)BLK_SIZE - 1);
	aligned_start = dst & ~((u64)BLK_SIZE - 1);
	aligned_end   = end & ~((u64)BLK_SIZE - 1);
 
	if (part_start) {
	    blknr = aligned_start >> BLK_BITS;	
		part_len = BLK_SIZE - part_start;
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
			return -EIO;
		memcpy(buf + part_start, src, part_len);
    	if ((blkdev->block_write(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
        	return -EIO;
		dst += part_len;
        src += part_len;
    }
    
	aligned_start = dst & ~((u64)BLK_SIZE - 1);
	blknr  = aligned_start >> BLK_BITS;
	blkcnt = (aligned_end - aligned_start) >> BLK_BITS;

	if ((blkdev->block_write(dev_id, blknr, blkcnt, (unsigned long *)(src))) != blkcnt)
		return -EIO;
    
    src += (blkcnt << BLK_BITS);
    dst += (blkcnt << BLK_BITS);

	if (part_end && dst < end) {
	    blknr = aligned_end >> BLK_BITS;	
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1) {
			return -EIO;
		}
		memcpy(buf, src, part_end);
    	if ((blkdev->block_write(dev_id, blknr, 1, (unsigned long*)buf)) != 1) {
            return -EIO;
    	}
	}
	return size;
}

int mt_part_register_device(part_dev_t *dev)
{
	printf("[mt_part_register_device]\n");
    	if (!mt_part_dev) {
		if (!dev->read)
		    dev->read = mt_part_generic_read;
		if (!dev->write)
		    dev->write = mt_part_generic_write;
		mt_part_dev = dev;

	mt_part_buf = (uchar*)malloc(BLK_SIZE * 2);
	printf("[mt_part_register_device]malloc %d : %x\n",(BLK_SIZE * 2),mt_part_buf);

#ifdef JIABO_Z1_GPT
	switch (mt_part_init_gpt(dev)) {
	case MT6572_GPT_VALID:
	    return 0;
	case MT6572_GPT_INVALID:
	    panic("J72_Z1: invalid GPT or required partition layout\n");
	case MT6572_GPT_ABSENT:
	    break;
	}
#endif

	#ifdef PMT
		part_init_pmt((unsigned long)dev->blkdev->lba,dev);
	#else
		mt_part_init((unsigned long)dev->blkdev->lba);
	#endif

    }
    return 0;
}
#else
int mt_part_generic_read(part_dev_t *dev, ulong src, uchar *dst, int size)
{
    int dev_id = dev->id;
    uchar *buf = &mt_part_buf[0];
    block_dev_desc_t *blkdev = dev->blkdev;
	ulong end, part_start, part_end, part_len, aligned_start, aligned_end;
    ulong blknr, blkcnt;

	if (!blkdev) {
        ERRMSG("No block device registered\n");
        return -ENODEV;
	}

	if (size == 0) 
		return 0;

	end = src + size;
	
	part_start    = src &  (BLK_SIZE - 1);
	part_end      = end &  (BLK_SIZE - 1);
	aligned_start = src & ~(BLK_SIZE - 1);
	aligned_end   = end & ~(BLK_SIZE - 1);
 
	if (part_start) {
	    blknr = aligned_start >> BLK_BITS;	
		part_len = BLK_SIZE - part_start;
		if(part_len>size)
		{
			part_len = size;
		}
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
			return -EIO;
		memcpy(dst, buf + part_start, part_len);
		dst += part_len;
        src += part_len;
    }
    
	aligned_start = src & ~(BLK_SIZE - 1);
	blknr  = aligned_start >> BLK_BITS;
	blkcnt = (aligned_end - aligned_start) >> BLK_BITS;
	
	if(blkcnt!=0)
	{
		if ((blkdev->block_read(dev_id, blknr, blkcnt, (unsigned long *)(dst))) != blkcnt)
			return -EIO;
	}

    src += (blkcnt << BLK_BITS);
    dst += (blkcnt << BLK_BITS);

	if (part_end && src < end) {
	    blknr = aligned_end >> BLK_BITS;	
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
			return -EIO;
		memcpy(dst, buf, part_end);
	}
	return size;
}

static int mt_part_generic_write(part_dev_t *dev, uchar *src, ulong dst, int size)
{
    int dev_id = dev->id;
    uchar *buf = &mt_part_buf[0];
    block_dev_desc_t *blkdev = dev->blkdev;
	ulong end, part_start, part_end, part_len, aligned_start, aligned_end;
    ulong blknr, blkcnt;

	if (!blkdev) {
        ERRMSG("No block device registered\n");
        return -ENODEV;
	}

	if (size == 0) 
		return 0;

	end = dst + size;
	
	part_start    = dst &  (BLK_SIZE - 1);
	part_end      = end &  (BLK_SIZE - 1);
	aligned_start = dst & ~(BLK_SIZE - 1);
	aligned_end   = end & ~(BLK_SIZE - 1);
 
	if (part_start) {
	    blknr = aligned_start >> BLK_BITS;	
		part_len = BLK_SIZE - part_start;
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
			return -EIO;
		memcpy(buf + part_start, src, part_len);
    	if ((blkdev->block_write(dev_id, blknr, 1, (unsigned long*)buf)) != 1)
        	return -EIO;
		dst += part_len;
        src += part_len;
    }
    
	aligned_start = dst & ~(BLK_SIZE - 1);
	blknr  = aligned_start >> BLK_BITS;
	blkcnt = (aligned_end - aligned_start) >> BLK_BITS;

	if ((blkdev->block_write(dev_id, blknr, blkcnt, (unsigned long *)(src))) != blkcnt)
		return -EIO;
    
    src += (blkcnt << BLK_BITS);
    dst += (blkcnt << BLK_BITS);

	if (part_end && dst < end) {
	    blknr = aligned_end >> BLK_BITS;	
		if ((blkdev->block_read(dev_id, blknr, 1, (unsigned long*)buf)) != 1) {
			return -EIO;
		}
		memcpy(buf, src, part_end);
    	if ((blkdev->block_write(dev_id, blknr, 1, (unsigned long*)buf)) != 1) {
            return -EIO;
    	}
	}
	return size;
}

int mt_part_register_device(part_dev_t *dev)
{
    printf("[mt_part_register_device]\n");
    if (!mt_part_dev) {
        if (!dev->read)
            dev->read = mt_part_generic_read;
        if (!dev->write)
            dev->write = mt_part_generic_write;
        mt_part_dev = dev;
		mt_part_buf = (uchar*)malloc(BLK_SIZE * 2);
    	printf("[mt_part_register_device]malloc %d : %x\n",(BLK_SIZE * 2),mt_part_buf);
        
#ifdef PMT
		 
	    part_init_pmt(BLK_NUM(1 * GB),dev);
#else
            mt_part_init(BLK_NUM(1 * GB));
#endif 
        }
	
    return 0;
}
#endif
part_dev_t *mt_part_get_device(void)
{
    if (mt_part_dev && !mt_part_dev->init && mt_part_dev->init_dev) 
    {
        mt_part_dev->init_dev(mt_part_dev->id);
        mt_part_dev->init = 1;
    }
    return mt_part_dev;
}

/**/
/*fastboot*/
/**/
#ifdef JIABO_Z1_GPT
unsigned int partition_get_first_index(void)
{
    return gpt_active ? PART_MAX_COUNT : 0;
}

unsigned int partition_get_end_index(void)
{
    return gpt_active ? PART_MAX_COUNT + gpt_entry_count : PART_MAX_COUNT;
}

static int gpt_legacy_index(const struct mt6572_gpt_entry *entry)
{
    unsigned int i;

    for (i = 0; i < sizeof(gpt_parts) / sizeof(gpt_parts[0]); i++) {
        if (gpt_parts[i].blocks && gpt_parts[i].first_lba == entry->first_lba)
            return i;
    }
    return -1;
}

static const struct mt6572_gpt_entry *get_gpt_entry(int index)
{
    if (gpt_active && index >= PART_MAX_COUNT &&
        (unsigned int)(index - PART_MAX_COUNT) < gpt_entry_count)
        return &gpt_entries[index - PART_MAX_COUNT];
    return NULL;
}

char *partition_get_raw_name(unsigned int index)
{
    const struct mt6572_gpt_entry *entry = get_gpt_entry(index);
    int legacy;

    if (!entry)
        return index < PART_MAX_COUNT ? g_part_name_map[index].r_name : NULL;
    legacy = gpt_legacy_index(entry);
    return legacy < 0 ? gpt_entries[index - PART_MAX_COUNT].name :
                       g_part_name_map[legacy].r_name;
}
#endif

unsigned int write_partition(unsigned size, unsigned char *partition)
{
    return 0;
}
int partition_get_legacy_index(const char *name)
{
	int index;

	for(index = 0;index<PART_MAX_COUNT && g_part_name_map[index].fb_name[0];index++){
		if(!strcmp(name,g_part_name_map[index].fb_name)){
#ifdef JIABO_Z1_GPT
			if (gpt_active && !lastest_part[index].size)
				return -1;
#endif
			printf("[%s]find %s %s index %d\n",__FUNCTION__,name,g_part_name_map[index].r_name,g_part_name_map[index].partition_idx);
			return g_part_name_map[index].partition_idx;
		}
	}
	return -1;
}

int partition_get_index(const char *name)
{
#ifdef JIABO_Z1_GPT
	unsigned int index;

	if (gpt_active) {
		for (index = 0; index < gpt_entry_count; index++) {
			if (gpt_entries[index].blocks &&
			    !strcmp(name, gpt_entries[index].name))
				return index + PART_MAX_COUNT;
		}
		return -1;
	}
#endif
	return partition_get_legacy_index(name);
}

u64 partition_get_offset(int index)
{
	part_t *p;

#ifdef JIABO_Z1_GPT
	const struct mt6572_gpt_entry *entry = get_gpt_entry(index);

	if (entry)
		return entry->blocks ? (u64)entry->first_lba * BLK_SIZE + g_user_virt_addr : (u64)-1;
#endif

	if (index < 0 || index >= PART_MAX_COUNT || !g_part_name_map[index].r_name[0])
		return -1;
	p = mt_part_get_partition(g_part_name_map[index].r_name);
	if(p == NULL)
		return -1;
	return (u64)p->startblk*BLK_SIZE;
}

u64 partition_get_size(int index)
{
	part_t *p;

#ifdef JIABO_Z1_GPT
	const struct mt6572_gpt_entry *entry = get_gpt_entry(index);

	if (entry)
		return entry->blocks ? (u64)entry->blocks * BLK_SIZE : (u64)-1;
#endif

	if (index < 0 || index >= PART_MAX_COUNT || !g_part_name_map[index].r_name[0])
		return -1;
	p = mt_part_get_partition(g_part_name_map[index].r_name);
	if(p == NULL)
		return -1;
	return (u64)p->blknum*BLK_SIZE;
}
int partition_get_type(int index, char **p_type)
{
#ifdef JIABO_Z1_GPT
	const struct mt6572_gpt_entry *entry = get_gpt_entry(index);

	if (entry) {
		int legacy = gpt_legacy_index(entry);

		*p_type = legacy < 0 ? "raw data" : g_part_name_map[legacy].partition_type;
		return 0;
	}
#endif
	*p_type = g_part_name_map[index].partition_type;
	return 0;

}
int partition_get_name(int index, char **p_name)
{
#ifdef JIABO_Z1_GPT
	if (get_gpt_entry(index)) {
		*p_name = gpt_entries[index - PART_MAX_COUNT].name;
		return 0;
	}
#endif
	*p_name = g_part_name_map[index].fb_name;
	return 0;
}
int is_support_erase(int index)
{
#ifdef JIABO_Z1_GPT
	const struct mt6572_gpt_entry *entry = get_gpt_entry(index);

	if (entry) {
		int legacy = gpt_legacy_index(entry);

		return !entry->read_only && legacy >= 0 && g_part_name_map[legacy].is_support_erase;
	}
#endif
	return g_part_name_map[index].is_support_erase;
}
int is_support_flash(int index)
{
#ifdef JIABO_Z1_GPT
	const struct mt6572_gpt_entry *entry = get_gpt_entry(index);

	if (entry) {
		int legacy = gpt_legacy_index(entry);

		return !entry->read_only && (legacy < 0 || g_part_name_map[legacy].is_support_dl);
	}
#endif
	return g_part_name_map[index].is_support_dl;
}
u64 emmc_write(u64 offset, void *data, u64 size)
{
	part_dev_t *dev = mt_part_get_device();
	return (u64)dev->write(dev,data,offset,(int)size);
}
u64 emmc_read(u64 offset, void *data, u64 size)
{
	part_dev_t *dev = mt_part_get_device();
	return (u64)dev->read(dev,offset,data,(int)size);
}
int emmc_erase(u64 offset, u64 size)
{
	return mmc_do_erase(0,offset,size);
}
unsigned long partition_reserve_size(void)
{
	unsigned long size = 0;	
	if(target_is_emmc_boot){
#ifdef MTK_EMMC_SUPPORT_OTP
		size += PART_SIZE_OTP;
#endif
		size += PART_SIZE_BMTPOOL*(128*1024);
	}

	return size;		
}

