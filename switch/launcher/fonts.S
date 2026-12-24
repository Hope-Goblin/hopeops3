// The launcher's fonts (fonts/), in the program itself. The assembler finds
// them by -Wa,-I with this folder (CMakeLists.txt).
    .section .rodata
    .macro font name, file
    .global \name
    .balign 16
\name:
    .incbin "\file"
    .balign 16
    .endm

    font font_title, "fonts/ChakraPetch-Bold.ttf"
    font font_label, "fonts/ChakraPetch-SemiBold.ttf"
    font font_body, "fonts/Barlow-Regular.ttf"
    font font_strong, "fonts/Barlow-SemiBold.ttf"
#if defined(__linux__)
    .section .note.GNU-stack,"",%progbits
#endif
