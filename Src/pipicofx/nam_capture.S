    .section .qspi_data,"a"
    .balign 4
    .global nam_capture_start
nam_capture_start:
    .incbin "third_party/nam_a2lite/ms_dsl_1_orange_212.namb"
    .global nam_capture_end
nam_capture_end:
#if defined(__linux__)
    .section .note.GNU-stack,"",@progbits
#endif
