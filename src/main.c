#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_vfs_dev.h"

#define TAG "UART_BRIDGE"

// UART1 - To SFP Device (using UART1 to avoid any console conflicts)
#define UART_SFP UART_NUM_1
#define UART_SFP_TXD (GPIO_NUM_17)  // You can change these pins based on your wiring
#define UART_SFP_RXD (GPIO_NUM_16)  // You can change these pins based on your wiring

// Common UART settings (adjust based on your SFP requirements)
#define UART_BAUD_RATE 115200
#define UART_DATA_BITS UART_DATA_8_BITS
#define UART_PARITY UART_PARITY_DISABLE
#define UART_STOP_BITS UART_STOP_BITS_1
#define UART_FLOW_CTRL UART_HW_FLOWCTRL_DISABLE

#define BUF_SIZE 256

// Task to forward data from console to SFP
static void console_to_sfp_task(void *pvParameters) {
    int c;  // Use int to properly handle EOF
    
    
    // Disable buffering on stdin
    setvbuf(stdin, NULL, _IONBF, 0);
    
    while (1) {
        // Read from console using standard I/O
        c = fgetc(stdin);
        if (c != EOF) {
            char ch = (char)c;
            // Forward to SFP UART
            uart_write_bytes(UART_SFP, &ch, 1);
            
        }
        
        // Small delay to prevent watchdog issues
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
    
    vTaskDelete(NULL);
}

// Task to forward data from SFP to console
static void sfp_to_console_task(void *pvParameters) {
    uint8_t data[BUF_SIZE];
    
    
    while (1) {
        // Read data from SFP UART
        int len = uart_read_bytes(UART_SFP, data, BUF_SIZE, 20 / portTICK_PERIOD_MS);
        
        if (len > 0) {
            // Forward raw data directly to console
            fwrite(data, 1, len, stdout);
            fflush(stdout);
        }
    }
    
    vTaskDelete(NULL);
}

static void init_uart_sfp(void) {
    // First uninstall the driver if it exists (in case of restart)
    uart_driver_delete(UART_SFP);
    
    uart_config_t uart_config = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_BITS,
        .parity = UART_PARITY,
        .stop_bits = UART_STOP_BITS,
        .flow_ctrl = UART_FLOW_CTRL,
        .source_clk = UART_SCLK_APB,
        .rx_flow_ctrl_thresh = 0,
    };
    
    // Configure UART1 parameters
    ESP_ERROR_CHECK(uart_param_config(UART_SFP, &uart_config));
    
    // Set UART1 pins - IMPORTANT: Configure pins AFTER param_config
    ESP_ERROR_CHECK(uart_set_pin(UART_SFP, UART_SFP_TXD, UART_SFP_RXD, 
                                  UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    
    // Install UART driver
    ESP_ERROR_CHECK(uart_driver_install(UART_SFP, BUF_SIZE * 2, BUF_SIZE * 2, 
                                        0, NULL, 0));
    
    // Set read timeout
    ESP_ERROR_CHECK(uart_set_rx_timeout(UART_SFP, 1));
    
    ESP_LOGI(TAG, "UART1 (SFP) initialized: %d baud, TX=GPIO%d, RX=GPIO%d", 
             UART_BAUD_RATE, UART_SFP_TXD, UART_SFP_RXD);
}

void app_main(void) {
    ESP_LOGI(TAG, "=================================");
    ESP_LOGI(TAG, "UART Bridge Starting...");
    ESP_LOGI(TAG, "=================================");
    
    // Small delay to let console stabilize
    vTaskDelay(100 / portTICK_PERIOD_MS);
    
    // Initialize SFP UART
    init_uart_sfp();
    
    ESP_LOGI(TAG, "Configuration:");
    ESP_LOGI(TAG, "  Console: Standard I/O (USB)");
    ESP_LOGI(TAG, "  SFP: UART1, TX=GPIO%d, RX=GPIO%d", UART_SFP_TXD, UART_SFP_RXD);
    ESP_LOGI(TAG, "  Baud: %d", UART_BAUD_RATE);
    ESP_LOGI(TAG, "=================================");
    ESP_LOGI(TAG, "Bridge Active!");
    ESP_LOGI(TAG, "For loopback test: connect GPIO%d to GPIO%d", UART_SFP_TXD, UART_SFP_RXD);
    ESP_LOGI(TAG, "Type anything to send to SFP device");
    ESP_LOGI(TAG, "=================================");
    
    // Create forwarding tasks
    xTaskCreate(console_to_sfp_task, "console_to_sfp", 4096, NULL, 10, NULL);
    xTaskCreate(sfp_to_console_task, "sfp_to_console", 4096, NULL, 10, NULL);
    
    // Main task just monitors
    while (1) {
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}