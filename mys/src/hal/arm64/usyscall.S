/**
 * @file src/hal/arm64/usyscall.S
 * @brief usyscall module for SexyOS.
 */
        .text

        .globl  __usys0
        .type   __usys0, %function
__usys0:
        mov     x8, x0
        svc     #0
        ret

        .globl  __usys3
        .type   __usys3, %function
__usys3:
        mov     x8, x0
        mov     x0, x1
        mov     x1, x2
        mov     x2, x3
        svc     #0
        ret

        .globl  __usys6
        .type   __usys6, %function
__usys6:
        mov     x8, x0
        mov     x0, x1
        mov     x1, x2
        mov     x2, x3
        mov     x3, x4
        mov     x4, x5
        mov     x5, x6
        svc     #0
        ret
