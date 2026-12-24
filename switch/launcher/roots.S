// Mozilla's list of certificate authorities, from the ca-certificates package of the machine that builds (CMakeLists.txt).
// mbed TLS wants a PEM text to end in a zero.
    .section .rodata
    .global tls_roots
    .global tls_roots_end
    .balign 16
tls_roots:
    .incbin "ca-certificates.crt"
    .byte 0
tls_roots_end:
#if defined(__linux__)
    .section .note.GNU-stack,"",%progbits
#endif
