/* vita-elf-create appends SCE metadata to the executable segment.
   Leave 8 KiB free before the SDK aligns the writable segment. */
SECTIONS { . = . + 0x2000; }
INSERT AFTER .eh_frame;
