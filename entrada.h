/* Run once in the home screen by envio.c, with rdi = {pthread_create, start of the new thread, the module's entry, its
   argument, sceKernelUsleep}: starts a thread and stops at the breakpoint, where envio.c takes over again. The thread
   waits 1.5 s before the module's own start-up code, which reads the kernel's memory: such reads, cut by envio.c's hold
   on the process, hung the whole home screen for LiveShell Engine. (Data, as the console doesn't let code be read.)
   SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>

extern const uint8_t entry_code[], entry_thread[], entry_end[];
__asm__(".section .rodata\n.intel_syntax noprefix\n"
        "entry_code:\n"
        "  sub rsp, 24\n"               /* (a call left it 8 off a multiple of 16) */
        "  mov rax, [rdi]\n"
        "  mov rdx, [rdi+8]\n"
        "  mov rcx, rdi\n"
        "  lea rdi, [rsp+8]\n"
        "  xor esi, esi\n"
        "  call rax\n"
        "  int3\n"
        "entry_thread:\n"
        "  push rbx\n"
        "  push r12\n"
        "  sub rsp, 8\n"
        "  mov rbx, rdi\n"
        "  mov r12d, 3\n"               /* three waits: one may be cut short when the process is let go of */
        "1: mov edi, 500000\n"
        "  call [rbx+32]\n"
        "  dec r12d\n"
        "  jnz 1b\n"
        "  mov rdi, [rbx+24]\n"
        "  mov rax, [rbx+16]\n"
        "  add rsp, 8\n"
        "  pop r12\n"
        "  pop rbx\n"
        "  jmp rax\n"
        "entry_end:\n"
        ".att_syntax prefix\n.previous\n");
