#include <stdio.h>
#include <string.h>
#include "esp_littlefs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"  
#include "freertos/task.h"  
#include "driver/spi_master.h"
#include "esp_http_server.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "driver/gpio.h"
#include "aes.h"
#include "aes_ctr.h"

#define PIN_SCK      8
#define PIN_MISO     5
#define PIN_MOSI     4
#define PIN_CS       1
#define PIN_FIRMWARE_SELECT  2
#define CMD_START 0xA1
#define CMD_DATA  0xA2
#define CMD_END   0xA3
#define ACK_OK 0x79

uint8_t ack;
uint8_t dummy = 0x00;
// uint8_t test[] = {0xEF, 0x55, 0x56, 0xAA};

static const char *TAG = "CUSTOMBOOT_SPI";
static spi_device_handle_t spi;

static const uint8_t aes_key[16] =
{
    0x2B,0x7E,0x15,0x16,
    0x28,0xAE,0xD2,0xA6,
    0xAB,0xF7,0x15,0x88,
    0x09,0xCF,0x4F,0x3C
};

static const uint8_t aes_counter[16] =
{
    0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00
};

typedef struct  __attribute__((packed)) 
{
    uint8_t command;
    uint8_t packet_no;
    uint16_t data_len;
    uint8_t data[256];
    uint32_t crc32;
}packet_t;

typedef struct __attribute__((packed))
{
    uint8_t ack;
    uint8_t reserved[sizeof(packet_t) - 1];   
}ack_packet_t;

uint32_t calculate_crc32(uint8_t *data, size_t len){
    uint32_t crc = 0xFFFFFFFF;
    for(size_t i = 0; i < len; i++){
        crc ^= data[i];
        for(int j = 0; j < 8; j++){
            if(crc & 1){
                crc = (crc >> 1) ^ 0xEDB88320;
            }else{
                crc >>= 1;
            }
        }
    }
    return crc ^ 0xFFFFFFFF;
}

esp_err_t spi_send(uint8_t *data, size_t len, uint8_t *prev_ack){
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = data,
        .rx_buffer = prev_ack
    };
    
    return spi_device_transmit(spi,&trans);
}

// esp_err_t spi_receive_ack(uint8_t *ack){
//     spi_transaction_t ack_trans = {
//         .length = 8,
//         .tx_buffer = &dummy,
//         .rx_buffer = ack
//     };

//     return spi_device_transmit(spi,&ack_trans);
// }

esp_err_t flash_firmware(const char *filename){
    FILE *f = fopen(filename,"rb");
    if(f == NULL){
        ESP_LOGE(TAG,"File not found: %s",filename);
        return ESP_FAIL;
    }

    char buf[256];
    size_t len;
    uint8_t packet_no = 1;
    packet_t pkt;
    ack_packet_t ack_pkt = {0};

    pkt.command = CMD_START;
    pkt.packet_no = 0;
    pkt.data_len = 0;
    pkt.crc32 = 0;
    spi_send((uint8_t *)&pkt,sizeof(pkt),(uint8_t *)&ack_pkt);
    vTaskDelay(pdMS_TO_TICKS(400));


    while((len = fread(buf,1,sizeof(buf),f)) > 0){
        pkt.command = CMD_DATA;
        pkt.packet_no = packet_no++;
        pkt.data_len = len;
        memcpy(pkt.data,buf,len);
        pkt.crc32 = calculate_crc32(pkt.data,pkt.data_len);
        AES_CTR_Process(pkt.data,len,aes_key,aes_counter);
        spi_send((uint8_t *)&pkt,sizeof(pkt),(uint8_t *)&ack_pkt);
        
        // spi_receive_ack(&ack);
        
        if(ack_pkt.ack == ACK_OK){
            ESP_LOGI(TAG,"Packet %d acknowledged",pkt.packet_no);
            ESP_LOGI(TAG,"Pkt=%d Len=%d CRC=0x%08lX",pkt.packet_no,pkt.data_len,pkt.crc32);
            ESP_LOGI(TAG, "ACK = 0x%02X", ack_pkt.ack);
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        else{
            ESP_LOGE(TAG,"Packet %d not acknowledged, aborting",pkt.packet_no);
            ESP_LOGI(TAG, "ACK = 0x%02X", ack_pkt.ack);
            fclose(f);
            return ESP_FAIL;
        }
        
        
    }
    vTaskDelay(pdMS_TO_TICKS(100));

    pkt.command = CMD_END;
    pkt.packet_no = 0;
    pkt.data_len = 0;
    pkt.crc32 = 0;
    spi_send((uint8_t *)&pkt,sizeof(pkt),(uint8_t *)&ack_pkt);
    
    fclose(f);
    ESP_LOGI(TAG,"Transfer complete");
    return ESP_OK;
}

extern const uint8_t upload_script_html_start[] asm("_binary_upload_script_html_start");
extern const uint8_t upload_script_html_end[] asm("_binary_upload_script_html_end");

static esp_err_t index_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req,(const char *)upload_script_html_start,upload_script_html_end - upload_script_html_start);
    return ESP_OK;
}

static esp_err_t status_get_handler(httpd_req_t *req){
    long fw1_size = 0;
    long fw2_size = 0;

    FILE *f1 = fopen("/littlefs/Firmware1.bin","rb");
    if(f1){
        fseek(f1,0,SEEK_END);
        fw1_size = ftell(f1);
        fclose(f1);
    }

    FILE *f2 = fopen("/littlefs/Firmware2.bin","rb");
    if(f2){
        fseek(f2,0,SEEK_END);
        fw2_size = ftell(f2);
        fclose(f2);
    }

    char json[128];
    snprintf(json,sizeof(json),"{\"fw1\":%ld,\"fw2\":%ld}",fw1_size, fw2_size);

    httpd_resp_set_type(req,"application/json");
    httpd_resp_sendstr(req,json);

    return ESP_OK;
}

static esp_err_t upload_post_handler1(httpd_req_t *req){
    FILE *f1 = fopen("/littlefs/Firmware1.bin","wb");
    if(f1 == NULL){
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,"Failed to create file");
        return ESP_FAIL;
    }
    char buf[1024];
    int remaining = req->content_len; //Length of the request body
    while(remaining > 0){
        int received = httpd_req_recv(req,buf,MIN(remaining,sizeof(buf)));
        if(received <= 0){
            fclose(f1);
            return ESP_FAIL;
        }
        fwrite(buf,1,received,f1);
        remaining -= received;
    }
    fclose(f1);
    ESP_LOGI(TAG,"Firmware1 uploaded (%d bytes)",req->content_len);
    // httpd_resp_sendstr(req,"Upload OK");
    return ESP_OK;
}

static esp_err_t upload_post_handler2(httpd_req_t *req){
    FILE *f2 = fopen("/littlefs/Firmware2.bin","wb");
    if(f2 == NULL){
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,"Failed to create file");
        return ESP_FAIL;
    }
    char buf[1024];
    int remaining = req->content_len; //Length of the request body
    while(remaining > 0){
        int received = httpd_req_recv(req,buf,MIN(remaining,sizeof(buf)));
        if(received <= 0){
            fclose(f2);
            return ESP_FAIL;
        }
        fwrite(buf,1,received,f2);
        remaining -= received;
    }
    fclose(f2);
    ESP_LOGI(TAG,"Firmware2 uploaded (%d bytes)",req->content_len);
    // httpd_resp_sendstr(req,"Upload OK");
    return ESP_OK;
}

static esp_err_t download_get_handler1(httpd_req_t *req){
    FILE *f1 = fopen("/littlefs/Firmware1.bin","rb");
    if(f1 == NULL){
        httpd_resp_send_err(req,HTTPD_404_NOT_FOUND,"File not found");
        return ESP_FAIL;
    }
    char buf[1024];
    size_t read_len;
    httpd_resp_set_type(req, "application/octet-stream"); //This is arbitrary binary data instead of text/html 

    httpd_resp_set_hdr(req,"Content-Disposition","attachment; filename=\"Firmware1.bin\""); //Download this file instead of displaying it. 

    while((read_len = fread(buf,1,sizeof(buf),f1))> 0){
        httpd_resp_send_chunk(req,buf,read_len);
    }
    fclose(f1);

    httpd_resp_send_chunk(req,NULL,0);

    return ESP_OK;
}

static esp_err_t download_get_handler2(httpd_req_t *req){
    FILE *f2 = fopen("/littlefs/Firmware2.bin","rb");
    if(f2 == NULL){
        httpd_resp_send_err(req,HTTPD_404_NOT_FOUND,"File not found");
        return ESP_FAIL;
    }
    char buf[1024];
    size_t read_len;
    httpd_resp_set_type(req, "application/octet-stream"); //This is arbitrary binary data instead of text/html 

    httpd_resp_set_hdr(req,"Content-Disposition","attachment; filename=\"Firmware2.bin\"");
    while((read_len = fread(buf,1,sizeof(buf),f2))> 0){
        httpd_resp_send_chunk(req,buf,read_len);
    }
    fclose(f2);

    httpd_resp_send_chunk(req,NULL,0);

    return ESP_OK;
}

void app_main(void)
{

gpio_config_t gpio_cnf = {
    .pin_bit_mask = 1ULL << PIN_FIRMWARE_SELECT,
    .mode = GPIO_MODE_INPUT,
    .pull_up_en = GPIO_PULLUP_DISABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
};
esp_err_t gpio_ret = gpio_config(&gpio_cnf);
if(gpio_ret != ESP_OK){
    ESP_LOGE(TAG,"Failed to configure GPIO");
    return;
}
ESP_LOGI(TAG,"GPIO configured successfully");

wifi_config_t wifi_config = {
    .sta = {
        .ssid = "Vaishali",
        .password = "1122archit",
    },
};

esp_vfs_littlefs_conf_t littlefs_conf = {
    .base_path ="/littlefs",
    .partition_label = "storage",
    .format_if_mount_failed = true
};

esp_err_t littlefs_ret = esp_vfs_littlefs_register(&littlefs_conf);
if(littlefs_ret != ESP_OK){
    ESP_LOGE(TAG, "Failed to register LittleFS");
    return;
}
ESP_LOGI(TAG, "LittleFS registered successfully");

spi_bus_config_t bus_cnf = {
    .mosi_io_num = PIN_MOSI,
    .miso_io_num = PIN_MISO,
    .sclk_io_num = PIN_SCK,
    .quadwp_io_num = -1,
    .quadhd_io_num = -1,
};

spi_device_interface_config_t dev_cnf = {
    .clock_speed_hz = 100000,
    .mode = 0,
    .spics_io_num = PIN_CS,
    .queue_size = 1
};

esp_err_t bus_init_ret = spi_bus_initialize(SPI2_HOST, &bus_cnf, SPI_DMA_CH_AUTO);
if(bus_init_ret != ESP_OK){
    ESP_LOGE(TAG,"Failed to initialize bus");
    return;
} 
ESP_LOGI(TAG,"SPI bus initialized");


esp_err_t add_dev_ret = spi_bus_add_device(SPI2_HOST, &dev_cnf, &spi);
if(add_dev_ret != ESP_OK){
    ESP_LOGE(TAG,"Failed to add device");
    return;
} 
ESP_LOGI(TAG,"Device added successfully");


ESP_ERROR_CHECK(nvs_flash_init());  
ESP_ERROR_CHECK(esp_netif_init()); 
ESP_ERROR_CHECK(esp_event_loop_create_default());
esp_netif_create_default_wifi_sta();
wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
ESP_ERROR_CHECK(esp_wifi_init(&cfg));
ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA,&wifi_config));

ESP_ERROR_CHECK(esp_wifi_start());

ESP_ERROR_CHECK(esp_wifi_connect());
vTaskDelay(pdMS_TO_TICKS(5000));

httpd_handle_t server = NULL;

httpd_config_t config = HTTPD_DEFAULT_CONFIG();

if (httpd_start(&server, &config) == ESP_OK)
{
    ESP_LOGI(TAG, "Server started");
}

httpd_uri_t upload_uri1 = {
    .uri      = "/upload/firmware1",
    .method   = HTTP_POST,
    .handler  = upload_post_handler1,
};

httpd_uri_t upload_uri2 = {
    .uri      = "/upload/firmware2",
    .method   = HTTP_POST,
    .handler  = upload_post_handler2,
};

httpd_uri_t download_uri1 = {
    .uri      = "/download/firmware1",
    .method   = HTTP_GET,
    .handler  = download_get_handler1,
};

httpd_uri_t download_uri2 = {
    .uri      = "/download/firmware2",
    .method   = HTTP_GET,
    .handler  = download_get_handler2,
};

httpd_uri_t index_uri = {
    .uri = "/",
    .method = HTTP_GET,
    .handler = index_get_handler,
};

httpd_uri_t status_uri = {
    .uri = "/status",
    .method = HTTP_GET,
    .handler = status_get_handler,
};

httpd_register_uri_handler(server,&upload_uri1);
httpd_register_uri_handler(server,&download_uri1);
httpd_register_uri_handler(server,&upload_uri2);
httpd_register_uri_handler(server,&download_uri2);
httpd_register_uri_handler(server, &index_uri);
httpd_register_uri_handler(server, &status_uri);


if(gpio_get_level(PIN_FIRMWARE_SELECT) == 0){
    ESP_LOGI(TAG,"Firmware select pin is LOW, flashing Firmware1.bin");
    flash_firmware("/littlefs/Firmware1.bin");
}
else{
    ESP_LOGI(TAG,"Firmware select pin is HIGH, flashing Firmware2.bin");
    flash_firmware("/littlefs/Firmware2.bin");
}


}
