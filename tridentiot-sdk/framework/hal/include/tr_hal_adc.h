/// ****************************************************************************
/// @file tr_hal_adc.h
///
/// @brief This is the common include file for the Trident HAL ADC driver
///
///
/// SPDX-License-Identifier: LicenseRef-TridentMSLA
/// SPDX-FileCopyrightText: 2025 Trident IoT, LLC <https://www.tridentiot.com>
/// ***************************************************************************

#ifndef TR_HAL_ADC_H_
#define TR_HAL_ADC_H_

#include "tr_hal_platform.h"


// ****************************************************************************
// ADC API functions
// ****************************************************************************

tr_hal_status_t tr_hal_adc_init(tr_hal_adc_settings_t* adc_settings);

tr_hal_status_t tr_hal_adc_uninit(void);

tr_hal_status_t tr_hal_adc_start(void);

tr_hal_status_t tr_hal_adc_read(uint32_t* result);

tr_hal_status_t tr_hal_adc_read_voltage(uint32_t* mV);


#endif //TR_HAL_ADC_H_
