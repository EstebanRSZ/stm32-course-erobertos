//  ******************************************************************************
// @file    fonts.h
// @author  MCD Application Team
// @brief   This file provides definition for fonts to be used for STM32
//          board's LCD driver
//  ******************************************************************************
// @attention
//
// Copyright (c) 2014 STMicroelectronics.
// All rights reserved.
//
// This software is licensed under terms that can be found in the LICENSE file
// in the root directory of this software component.
// If no LICENSE file comes with this software, it is provided AS-IS.
//
//  ******************************************************************************

/* -
 * Define sFONT, que reúne el ancho, el alto y un puntero a la tabla de píxeles de una
 * fuente. Declara los descriptores de fuente, incluidos Font8 y Font12, que usa la OLED.
 */

// Define to prevent recursive inclusion -------------------------------------
#ifndef __FONTS_H
#define __FONTS_H

#ifdef __cplusplus
 extern "C" {
#endif

// Includes ------------------------------------------------------------------
#include <stdint.h>

// @addtogroup Utilities
// @{

// @addtogroup STM32_EVAL
// @{

// @addtogroup Common
// @{

// @addtogroup FONTS
// @{

// @defgroup FONTS_Exported_Types
// @{
typedef struct _tFont // Descripción de una fuente de letra
{
  const uint8_t *table; // Mapa de bits de todos los caracteres
  uint16_t Width; // Ancho de cada carácter en píxeles
  uint16_t Height; // Alto de cada carácter en píxeles
} sFONT; // Nombre del tipo

extern sFONT Font24; // Fuentes declaradas; este proyecto solo compila Font12 y Font8
extern sFONT Font20;
extern sFONT Font16;
extern sFONT Font12;
extern sFONT Font8;
// @}

// @defgroup FONTS_Exported_Constants
// @{
#define LINE(x) ((x) * (((sFONT *)BSP_LCD_GetFont())->Height)) // Macro para la librería LCD de ST (no se usa)

// @}

// @defgroup FONTS_Exported_Macros
// @{
// @}

// @defgroup FONTS_Exported_Functions
// @{
// @}

#ifdef __cplusplus
}
#endif

#endif // __FONTS_H

// @}

// @}

// @}

// @}

// @}
