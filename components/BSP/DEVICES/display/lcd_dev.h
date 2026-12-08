/**
 ******************************************************************************
 * @file    lcd_dev.h
 * @brief   L1 设备层：显示设备的生命周期编排（初始化 / 背光）
 *
 * @note    分层位置：L1（DEVICES/display）。只编排驱动层（panel_ili9341）与
 *          L0（lcd_port）的引脚/延时；**不含任何控制器寄存器细节**——
 *          初始化序列已数据化到 ili9341_regs，本层不再知道 ILI9341 的任何命令。
 *          不含 HAL / STM32 符号。
 ******************************************************************************
 */

#ifndef LCD_DEV_H
#define LCD_DEV_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>

#include "display/lcd_types.h"

/**
 * @brief 初始化显示设备：关背光 → 初始化底层显示 Port → 面板复位与寄存器序列 → 打开显示 → 清黑屏
 * @retval LCD_OK       就绪
 * @retval LCD_ERR_BUSY 底层显示 Port / 总线加锁超时
 * @retval LCD_ERR_BUS  底层初始化、寄存器或清屏写入失败
 * @note  内部初始化 GPIO 与 SPI，失败由本次返回值报告。
 * @note  **不含背光点亮**：调用方应在首帧上屏后再调用 lcd_bl_on()，
 *        以避免「上电白屏 → 首帧闪入」的可见跳变。
 * @note  幂等（重复调用只是重跑一遍时序，不会破坏状态）。
 */
lcd_err_t lcd_dev_init(void);

/**
 * @brief 提交一块 RGB565 位图到屏幕（阻塞直到传输完成）
 * @param x,y     左上角（可见区坐标）
 * @param w,h     尺寸（>0，须落在屏内）
 * @param rgb565  像素数据：每像素 2 字节、高字节在前、行优先
 */
lcd_err_t lcd_dev_blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                       const uint8_t *rgb565);

/** @brief 打开背光（极性由 CONFIG/board.h 决定） */
void lcd_bl_on(void);

/** @brief 关闭背光 */
void lcd_bl_off(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_DEV_H */
