/* Keep >=128 KiB dynamic headroom plus a 32 KiB stack budget in HWRAM.
 * The separate audio arena is in LWRAM; this protects future driver/control work.
 * This is a static link guard; the remaining tail is shared by heap and stack. */
ASSERT(___end + 0x28000 <= 0x06100000,
       "Rygar: less than 128 KiB dynamic HWRAM + 32 KiB stack budget remains")

/* A separately loaded native SH-2 region. It is omitted from A.BIN and is
 * copied to LWRAM from COLD.BIN before any game code is executed. */
SECTIONS {
    .rygar_cold 0x00248000 : {
        ___rygar_cold_start = .;
        KEEP(*(.rygar_cold.text))
        KEEP(*(.rygar_cold.rodata))
        . = ALIGN(4);
        ___rygar_cold_end = .;
    }
}
INSERT AFTER .text;
ASSERT(ALIGN(SIZEOF(.rygar_cold),2048) <= 0xB8000,
       "Rygar: native cold code exceeds LWRAM, including CD-sector rounding")
