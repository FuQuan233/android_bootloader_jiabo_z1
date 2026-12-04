#ifndef MT6572_GPT_H
#define MT6572_GPT_H

#define MT6572_GPT_SECTOR_SIZE 512
#define MT6572_GPT_MAX_ENTRIES 128
#define MT6572_GPT_NAME_LENGTH 36

enum mt6572_gpt_status {
	MT6572_GPT_ABSENT,
	MT6572_GPT_VALID,
	MT6572_GPT_INVALID,
};

struct mt6572_gpt_part {
	/* Case-insensitive ASCII names separated by '|'. */
	const char *names;
	unsigned int first_lba;
	unsigned int blocks;
};

struct mt6572_gpt_entry {
	char name[MT6572_GPT_NAME_LENGTH + 1];
	unsigned int first_lba;
	unsigned int blocks;
	int read_only;
};

/*
 * Read a GPT on the eMMC USER area. Both the callback and results use raw
 * USER LBAs (not the bootloader's translated storage addresses). The
 * callback returns zero on success. Pass one DMA-safe 512-byte buffer.
 * Results for missing names are zero; all results are zero on failure.
 * Call once during storage initialization, without concurrent access.
 */
enum mt6572_gpt_status mt6572_gpt_scan(unsigned int sectors,
	int (*read_sector)(void *device, unsigned int lba, void *sector),
	void *device, struct mt6572_gpt_part *parts, unsigned int nr_parts,
	void *sector_buffer);

/* entries must have room for MT6572_GPT_MAX_ENTRIES records. */
enum mt6572_gpt_status mt6572_gpt_scan_entries(unsigned int sectors,
	int (*read_sector)(void *device, unsigned int lba, void *sector),
	void *device, struct mt6572_gpt_part *parts, unsigned int nr_parts,
	void *sector_buffer, struct mt6572_gpt_entry *entries,
	unsigned int *nr_entries);

#endif
