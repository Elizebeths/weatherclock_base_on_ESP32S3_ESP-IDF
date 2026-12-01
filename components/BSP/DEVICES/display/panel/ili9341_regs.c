/**
 ******************************************************************************
 * @file    ili9341_regs.c
 * @brief   ILI9341 初始化命令与参数序列（数据定义）
 *
 * @note    旧面板参数（LCD_LEGACY_*）源自 lcdLib-of-240x320-SPI-TFT-ST7789/Devices/lcd_font.c 第 3–59 行。
 *          ILI9341 上电使用本文件中的 ILI9341_INIT_SEQ。
 ******************************************************************************
 */

#include "display/panel/ili9341_regs.h"

#include <stddef.h> /* NULL */

/* ---- 命令码 ---- */
const uint8_t ILI9341_SLPOUT = 0x11;
const uint8_t ILI9341_INVON = 0x21;
const uint8_t ILI9341_DISPON = 0x29;
const uint8_t ILI9341_CASET = 0x2A;
const uint8_t ILI9341_RASET = 0x2B;
const uint8_t ILI9341_RAMWR = 0x2C;
const uint8_t ILI9341_MADCTL = 0x36;
const uint8_t ILI9341_COLMOD = 0x3A;

/* ---- 命令参数 ---- */
/* ILI9341 竖屏配置，初始使用 BGR 色序。 */
const uint8_t ILI9341_MADCTL_DAT[] = {0x88};

/* ILI9341 RGB565，每像素 16 位。 */
const uint8_t ILI9341_COLMOD_DAT[] = {0x55};

/* 旧面板寄存器及参数。 */
const uint8_t LCD_LEGACY_PORCTRL = 0xB2;
const uint8_t LCD_LEGACY_PORCTRL_DAT[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};

const uint8_t LCD_LEGACY_GCTRL = 0xB7;
const uint8_t LCD_LEGACY_GCTRL_DAT[] = {0x35};

const uint8_t LCD_LEGACY_VCOMS = 0xBB;
const uint8_t LCD_LEGACY_VCOMS_DAT[] = {0x35};

const uint8_t LCD_LEGACY_LCMCTRL = 0xC0;
const uint8_t LCD_LEGACY_LCMCTRL_DAT[] = {0x2C};

const uint8_t LCD_LEGACY_VDVVRHEN = 0xC2;
const uint8_t LCD_LEGACY_VDVVRHEN_DAT[] = {0x01};

const uint8_t LCD_LEGACY_VRHS = 0xC3;
const uint8_t LCD_LEGACY_VRHS_DAT[] = {0x13};

const uint8_t LCD_LEGACY_VDVS = 0xC4;
const uint8_t LCD_LEGACY_VDVS_DAT[] = {0x20};

const uint8_t LCD_LEGACY_FRCTRL2 = 0xC6;
const uint8_t LCD_LEGACY_FRCTRL2_DAT[] = {0x0F};

const uint8_t LCD_LEGACY_PWCTRL1 = 0xD0;
const uint8_t LCD_LEGACY_PWCTRL1_DAT[] = {0xA4, 0xA1};

const uint8_t LCD_LEGACY_PVGAMCTRL = 0xE0;
const uint8_t LCD_LEGACY_PVGAMCTRL_DAT[] = {0xF0, 0x00, 0x04, 0x04, 0x04, 0x05, 0x29,
                                        0x33, 0x3E, 0x38, 0x12, 0x12, 0x28, 0x30};
const uint8_t LCD_LEGACY_NVGAMCTRL = 0xE1;
const uint8_t LCD_LEGACY_NVGAMCTRL_DAT[] = {0xF0, 0x07, 0x0A, 0x0D, 0x0B, 0x07, 0x28,
                                       0x33, 0x3E, 0x36, 0x14, 0x14, 0x29, 0x32};

/* ILI9341 上电初始化序列，表中顺序即发送顺序。 */
const ili9341_init_step_t ILI9341_INIT_SEQ[] = {
    /* 命令、参数、参数字节数、执行后延时（ms） */
    {ILI9341_SLPOUT, NULL, 0U, 120U},
    {ILI9341_MADCTL, ILI9341_MADCTL_DAT, 1U, 0U},
    {ILI9341_COLMOD, ILI9341_COLMOD_DAT, 1U, 0U},

    {0xCF, (const uint8_t[]){0x00, 0xAA, 0xE0}, 3U, 0U},
    {0xED, (const uint8_t[]){0x67, 0x03, 0x12, 0x81}, 4U, 0U},
    {0xE8, (const uint8_t[]){0x8A, 0x01, 0x78}, 3U, 0U},
    {0xCB, (const uint8_t[]){0x39, 0x2C, 0x00, 0x34, 0x02}, 5U, 0U},
    {0xF7, (const uint8_t[]){0x20}, 1U, 0U},
    {0xEA, (const uint8_t[]){0x00, 0x00}, 2U, 0U},
    {0xC0, (const uint8_t[]){0x23}, 1U, 0U},
    {0xC1, (const uint8_t[]){0x11}, 1U, 0U},
    {0xC5, (const uint8_t[]){0x43, 0x4C}, 2U, 0U},
    {0xC7, (const uint8_t[]){0xA0}, 1U, 0U},
    {0xB1, (const uint8_t[]){0x00, 0x1B}, 2U, 0U},
    {0xF2, (const uint8_t[]){0x00}, 1U, 0U},
    {0x26, (const uint8_t[]){0x01}, 1U, 0U},
    {0xE0, (const uint8_t[]){
         0x1F, 0x36, 0x36, 0x3A, 0x0C, 0x05, 0x4F, 0x87,
         0x3C, 0x08, 0x11, 0x35, 0x19, 0x13, 0x00
     }, 15U, 0U},
    {0xE1, (const uint8_t[]){
         0x00, 0x09, 0x09, 0x05, 0x13, 0x0A, 0x30, 0x78,
         0x43, 0x07, 0x0E, 0x0A, 0x26, 0x2C, 0x1F
     }, 15U, 0U},
    {0xB7, (const uint8_t[]){0x07}, 1U, 0U},
    {0xB6, (const uint8_t[]){0x08, 0x82, 0x27}, 3U, 0U},

    {0x20, NULL, 0U, 0U}, /* 关闭反显 */
    {ILI9341_DISPON, NULL, 0U, 0U},
};

const uint16_t ILI9341_INIT_SEQ_LEN =
    (uint16_t)(sizeof(ILI9341_INIT_SEQ) / sizeof(ILI9341_INIT_SEQ[0]));

