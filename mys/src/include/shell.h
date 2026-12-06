/**
 * @file src/include/shell.h
 * @brief shared kernel shell
 */
#ifndef SEXYOS_SHELL_H
#define SEXYOS_SHELL_H

void kernel_shell(int bios);
void kernel_symbols_init(void);
void kernel_app_dlls_init(void);

#endif
