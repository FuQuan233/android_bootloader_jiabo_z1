#include "gpt.h"

#define GPT_HEADER_SIZE 92
#define GPT_ENTRY_SIZE 128
#define GPT_NAME_OFFSET 56
#define GPT_ENTRIES_PER_SECTOR (MT6572_GPT_SECTOR_SIZE / GPT_ENTRY_SIZE)

struct gpt_range {
	unsigned int first;
	unsigned int last;
};

/* Overlap checking needs 1 KiB. Keep it off the preloader's small stack. */
static struct gpt_range used_ranges[MT6572_GPT_MAX_ENTRIES];

static unsigned int read_le32(const unsigned char *bytes)
{
	return (unsigned int)bytes[0] |
	       ((unsigned int)bytes[1] << 8) |
	       ((unsigned int)bytes[2] << 16) |
	       ((unsigned int)bytes[3] << 24);
}

static int read_lba(const unsigned char *bytes, unsigned int *lba)
{
	*lba = read_le32(bytes);
	return read_le32(bytes + 4) == 0;
}

static unsigned int crc32_update(unsigned int crc, const unsigned char *data,
				unsigned int size)
{
	unsigned int bit;

	while (size--) {
		crc ^= *data++;
		for (bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
	}

	return crc;
}

static int guid_is_zero(const unsigned char *guid)
{
	unsigned int i;
	unsigned char byte = 0;

	for (i = 0; i < 16; i++)
		byte |= guid[i];

	return byte == 0;
}

static unsigned char ascii_lower(unsigned char byte)
{
	if (byte >= 'A' && byte <= 'Z')
		return byte + ('a' - 'A');
	return byte;
}

static int name_matches(const unsigned char *name, const char *aliases)
{
	const char *end;
	unsigned int i, len;

	while (aliases && *aliases) {
		for (end = aliases; *end && *end != '|'; end++)
			;
		len = end - aliases;

		if (len && len <= MT6572_GPT_NAME_LENGTH &&
		    (len == MT6572_GPT_NAME_LENGTH ||
		     (name[2 * len] == 0 && name[2 * len + 1] == 0))) {
			for (i = 0; i < len; i++) {
				if (name[2 * i + 1] ||
				    ascii_lower(name[2 * i]) != ascii_lower(aliases[i]))
					break;
			}
			if (i == len)
				return 1;
		}
		aliases = *end ? end + 1 : end;
	}
	return 0;
}

static void record_name(const unsigned char *entry, unsigned int first,
			unsigned int last, struct mt6572_gpt_entry *entries,
			unsigned int *nr_entries)
{
	const unsigned char *name = entry + GPT_NAME_OFFSET;
	struct mt6572_gpt_entry *result = &entries[*nr_entries];
	unsigned int i, length;
	unsigned char ch, lower;

	for (length = 0; length < MT6572_GPT_NAME_LENGTH; length++) {
		ch = name[2 * length];
		lower = ascii_lower(ch);
		if (!ch && !name[2 * length + 1])
			break;
		if (name[2 * length + 1] ||
		    !((lower >= 'a' && lower <= 'z') ||
		      (ch >= '0' && ch <= '9') || ch == '_' ||
		      ch == '-' || ch == '.'))
			return;
		result->name[length] = ch;
	}
	if (!length)
		return;
	result->name[length] = 0;

	for (i = 0; i < *nr_entries; i++) {
		if (name_matches(name, entries[i].name)) {
			/* A name shared by multiple ranges cannot be addressed. */
			entries[i].blocks = 0;
			return;
		}
	}
	result->first_lba = first;
	result->blocks = last - first + 1;
	/* GPT attribute 60 is read-only for Android's data partition type. */
	result->read_only = !!(entry[55] & 0x10);
	(*nr_entries)++;
}

static int record_entry(const unsigned char *entry, unsigned int first_usable,
			unsigned int last_usable, unsigned int *used,
			struct mt6572_gpt_part *parts, unsigned int nr_parts,
			struct mt6572_gpt_entry *names, unsigned int *nr_names)
{
	struct mt6572_gpt_part *match = 0;
	unsigned int first, last, i;

	if (guid_is_zero(entry))
		return 1;
	if (guid_is_zero(entry + 16) ||
	    !read_lba(entry + 32, &first) || !read_lba(entry + 40, &last) ||
	    first < first_usable || last > last_usable || first > last)
		return 0;

	for (i = 0; i < *used; i++) {
		if (first <= used_ranges[i].last && last >= used_ranges[i].first)
			return 0;
	}

	used_ranges[*used].first = first;
	used_ranges[*used].last = last;
	(*used)++;

	for (i = 0; i < nr_parts; i++) {
		if (!name_matches(entry + GPT_NAME_OFFSET, parts[i].names))
			continue;
		if (match || parts[i].blocks)
			return 0;
		match = &parts[i];
	}
	if (match) {
		match->first_lba = first;
		match->blocks = last - first + 1;
	}
	if (names)
		record_name(entry, first, last, names, nr_names);
	return 1;
}

static enum mt6572_gpt_status probe_header(unsigned int header_lba,
	unsigned int sectors, int (*read_sector)(void *, unsigned int, void *),
	void *device, struct mt6572_gpt_part *parts, unsigned int nr_parts,
	unsigned char *sector, struct mt6572_gpt_entry *names, unsigned int *nr_names)
{
	static const unsigned char signature[] = "EFI PART";
	unsigned int disk_last = sectors - 1;
	unsigned int self, alternate, first_usable, last_usable, table;
	unsigned int header_size, header_crc, entries_crc, crc;
	unsigned int entries, table_sectors, lba, i, count, used = 0;

	if (read_sector(device, header_lba, sector))
		return MT6572_GPT_INVALID;
	for (i = 0; i < sizeof(signature) - 1; i++) {
		if (sector[i] != signature[i])
			return MT6572_GPT_ABSENT;
	}

	header_size = read_le32(sector + 12);
	header_crc = read_le32(sector + 16);
	if (read_le32(sector + 8) != 0x00010000 ||
	    header_size < GPT_HEADER_SIZE || header_size > MT6572_GPT_SECTOR_SIZE ||
	    read_le32(sector + 20) != 0)
		return MT6572_GPT_INVALID;

	for (i = 16; i < 20; i++)
		sector[i] = 0;
	crc = crc32_update(~0U, sector, header_size) ^ ~0U;
	if (crc != header_crc)
		return MT6572_GPT_INVALID;

	if (!read_lba(sector + 24, &self) || !read_lba(sector + 32, &alternate) ||
	    !read_lba(sector + 40, &first_usable) ||
	    !read_lba(sector + 48, &last_usable) ||
	    !read_lba(sector + 72, &table) ||
	    self != header_lba || alternate != (header_lba == 1 ? disk_last : 1) ||
	    first_usable > last_usable || guid_is_zero(sector + 56))
		return MT6572_GPT_INVALID;

	entries = read_le32(sector + 80);
	entries_crc = read_le32(sector + 88);
	if (!entries || entries > MT6572_GPT_MAX_ENTRIES ||
	    read_le32(sector + 84) != GPT_ENTRY_SIZE)
		return MT6572_GPT_INVALID;
	table_sectors = (entries + GPT_ENTRIES_PER_SECTOR - 1) /
			GPT_ENTRIES_PER_SECTOR;
	if (first_usable < 2 + table_sectors || disk_last <= table_sectors ||
	    last_usable >= disk_last - table_sectors)
		return MT6572_GPT_INVALID;

	if (header_lba == 1) {
		if (table < 2 || table >= first_usable ||
		    table_sectors > first_usable - table)
			return MT6572_GPT_INVALID;
	} else if (table <= last_usable || table >= disk_last ||
		   table_sectors > disk_last - table) {
		return MT6572_GPT_INVALID;
	}

	crc = ~0U;
	for (lba = table; entries; lba++) {
		if (read_sector(device, lba, sector))
			return MT6572_GPT_INVALID;

		count = entries < GPT_ENTRIES_PER_SECTOR ?
			entries : GPT_ENTRIES_PER_SECTOR;
		crc = crc32_update(crc, sector, count * GPT_ENTRY_SIZE);
		for (i = 0; i < count; i++) {
			if (!record_entry(sector + i * GPT_ENTRY_SIZE,
					  first_usable, last_usable, &used,
					  parts, nr_parts, names, nr_names))
				return MT6572_GPT_INVALID;
		}
		entries -= count;
	}
	if ((crc ^ ~0U) != entries_crc)
		return MT6572_GPT_INVALID;

	return MT6572_GPT_VALID;
}

static void clear_results(struct mt6572_gpt_part *parts, unsigned int nr_parts)
{
	unsigned int i;

	for (i = 0; i < nr_parts; i++) {
		parts[i].first_lba = 0;
		parts[i].blocks = 0;
	}
}

enum mt6572_gpt_status mt6572_gpt_scan_entries(unsigned int sectors,
	int (*read_sector)(void *device, unsigned int lba, void *sector),
	void *device, struct mt6572_gpt_part *parts, unsigned int nr_parts,
	void *sector_buffer, struct mt6572_gpt_entry *names, unsigned int *nr_names)
{
	unsigned char *sector = sector_buffer;
	enum mt6572_gpt_status primary, backup;
	unsigned int i;

	clear_results(parts, nr_parts);
	if (names)
		*nr_names = 0;
	if (sectors < 6)
		return MT6572_GPT_INVALID;

	primary = probe_header(1, sectors, read_sector, device, parts,
			       nr_parts, sector, names, nr_names);
	if (primary == MT6572_GPT_VALID)
		return primary;

	clear_results(parts, nr_parts);
	if (names)
		*nr_names = 0;
	backup = probe_header(sectors - 1, sectors, read_sector, device, parts,
			      nr_parts, sector, names, nr_names);
	if (backup == MT6572_GPT_VALID)
		return backup;
	clear_results(parts, nr_parts);
	if (names)
		*nr_names = 0;

	if (primary == MT6572_GPT_INVALID || backup == MT6572_GPT_INVALID ||
	    read_sector(device, 0, sector))
		return MT6572_GPT_INVALID;

	/* A surviving protective MBR still identifies a corrupt GPT disk. */
	if (sector[510] == 0x55 && sector[511] == 0xaa) {
		for (i = 0; i < 4; i++) {
			if (sector[446 + 16 * i + 4] == 0xee)
				return MT6572_GPT_INVALID;
		}
	}
	return MT6572_GPT_ABSENT;
}

enum mt6572_gpt_status mt6572_gpt_scan(unsigned int sectors,
	int (*read_sector)(void *device, unsigned int lba, void *sector),
	void *device, struct mt6572_gpt_part *parts, unsigned int nr_parts,
	void *sector_buffer)
{
	return mt6572_gpt_scan_entries(sectors, read_sector, device, parts,
				      nr_parts, sector_buffer, 0, 0);
}
