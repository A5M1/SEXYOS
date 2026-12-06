/**
 * @file src/boot/splash.h
 * @brief splash module for SexyOS.
 */
#ifndef LP_SPLASH_H
#define LP_SPLASH_H

void splash_init(void *system_table);
void splash_stage(int stage);
void splash_done(void);

#endif
