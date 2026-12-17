// The game's pack, read straight from flash.
    .section .rodata.su_pack, "a"
    .balign 16
    .global su_pack_data
su_pack_data:
    .incbin SU_PACK
    .global su_pack_end
su_pack_end:
    .byte 0
