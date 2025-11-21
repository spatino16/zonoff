/// ****************************************************************************
/// @file radio_cli_hw.c
///
/// @brief Radio CLIHardware setup for the DKNCZ20 board with UART on USB
///
///
/// SPDX-License-Identifier: LicenseRef-TridentMSLA
/// SPDX-FileCopyrightText: 2025 Trident IoT, LLC <https://www.tridentiot.com>
/// ***************************************************************************

#include "zpal_uart.h"
#include "zpal_uart_gpio.h"
#include "zpal_misc.h"
#include <tr_board_DKNCZ20.h>
#include "tr_hal_gpio.h"
#include "FreeRTOS.h"
#include "timers.h"

/*Setup for debug and remote CLI uart*/

// Uart buffers
#define COMM_INT_TX_BUFFER_SIZE 192
#define COMM_INT_RX_BUFFER_SIZE 256

static uint8_t tx_data[COMM_INT_TX_BUFFER_SIZE] __attribute__ ((aligned(4)));
static uint8_t rx_data[COMM_INT_RX_BUFFER_SIZE] __attribute__ ((aligned(4)));

static const zpal_uart_config_ext_t ZPAL_UART_CONFIG_GPIO = {
  .txd_pin = TR_BOARD_UART0_TX,
  .rxd_pin = TR_BOARD_UART0_RX,
  .cts_pin = 0, // Not used.
  .rts_pin = 0, // Not used.
  .uart_wakeup = false
};

zpal_uart_config_t CLI_UART_CONFIG =
{
  .id = ZPAL_UART0,
  .tx_buffer = tx_data,
  .tx_buffer_len = COMM_INT_TX_BUFFER_SIZE,
  .rx_buffer = rx_data,
  .rx_buffer_len = COMM_INT_RX_BUFFER_SIZE,
  .baud_rate = 230400,
  .data_bits = 8,
  .parity_bit = ZPAL_UART_NO_PARITY,
  .stop_bits = ZPAL_UART_STOP_BITS_1,
  .receive_callback = NULL,
  .ptr = &ZPAL_UART_CONFIG_GPIO,
};

static tr_hal_gpio_pin_t pin = {0};
static TimerHandle_t pulse_timer = NULL;
static StaticTimer_t pulse_timer_buffer;

static void gpio_timer_cb(__attribute__((unused)) TimerHandle_t xTimer)
{
  tr_hal_gpio_set_output(pin, TR_HAL_GPIO_LEVEL_HIGH);
}

void radio_cli_hw_gpio_pulse(
  uint32_t pin_number,
  uint32_t width)
{
  pin.pin = pin_number;
  tr_hal_gpio_settings_t gpio_setting = DEFAULT_GPIO_OUTPUT_CONFIG;
  tr_hal_gpio_init(pin, &gpio_setting);

  tr_hal_gpio_set_output(pin, TR_HAL_GPIO_LEVEL_LOW);

  if (NULL == pulse_timer)
  {
    // Create the timer once on the first pulse.
    pulse_timer = xTimerCreateStatic("GPIO pulse width",
                                      pdMS_TO_TICKS(width),
                                      pdFALSE,
                                      NULL,
                                      gpio_timer_cb,
                                      &pulse_timer_buffer);
  }

  xTimerChangePeriod(pulse_timer, pdMS_TO_TICKS(width), 0);
  xTimerStart(pulse_timer, 0);
}
