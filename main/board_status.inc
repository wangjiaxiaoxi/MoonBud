// Waveshare ESP32-S3-Touch-AMOLED-2.16. Share the BSP bus, never change power rails.
#include "esp_netif_sntp.h"
#include <time.h>
static i2c_master_dev_handle_t pmu,rtc;
static bool pwr_ready;
static bool reg_read(i2c_master_dev_handle_t dev,uint8_t reg,uint8_t *out,size_t n)
{
    return dev && i2c_master_transmit_receive(dev,&reg,1,out,n,15)==ESP_OK;
}
static bool reg_write(i2c_master_dev_handle_t dev,uint8_t reg,uint8_t data)
{
    uint8_t b[]={reg,data};
    return dev && i2c_master_transmit(dev,b,sizeof b,15)==ESP_OK;
}
static void status_init(void)
{
    i2c_master_bus_handle_t bus=bsp_i2c_get_handle();
    if(!bus)return;
    i2c_device_config_t cfg={.dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=0x34,.scl_speed_hz=100000};
    if(i2c_master_bus_add_device(bus,&cfg,&pmu)==ESP_OK){
        uint8_t enable,id;
        if(reg_read(pmu,3,&id,1) && (id&0xcf)==0x4a && reg_read(pmu,0x41,&enable,1)){
            // AXP2101 IRQ2 bit 3 only. Discard the power-on press.
            pwr_ready=reg_write(pmu,0x49,8) && reg_write(pmu,0x41,enable|8);
        }
    }
    cfg.device_address=0x51;
    (void)i2c_master_bus_add_device(bus,&cfg,&rtc);
}
static uint8_t to_bcd(unsigned n){return (n/10)*16+n%10;}
static unsigned from_bcd(uint8_t v){return (v&15)>9?255:(v>>4)*10+(v&15);}
static void board_clock(mb_view_t *v)
{
    static bool started,updated;
    if(v->net.wifi==VL_WIFI_UP && !started){
        esp_sntp_config_t cfg=ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.aliyun.com");
        started=esp_netif_sntp_init(&cfg)==ESP_OK;
    }
    time_t t=time(NULL);
    if(t>1704067200){
        t+=8*3600; // China Standard Time
        v->minutes=(t/60)%1440;v->clock_valid=true;
        if(!updated && rtc){
            uint8_t mode;
            if(reg_read(rtc,0,&mode,1) && !(mode&0x22)){
                uint8_t b[]={4,to_bcd(t%60),to_bcd(v->minutes%60),to_bcd(v->minutes/60)};
                updated=i2c_master_transmit(rtc,b,sizeof b,15)==ESP_OK;
            }
        }
    }else{
        uint8_t b[3],mode;
        if(reg_read(rtc,0,&mode,1) && !(mode&0x22) && reg_read(rtc,4,b,3) &&
           !(b[0]&0x80) && from_bcd(b[1])<60 && from_bcd(b[2])<24){
            v->minutes=60*from_bcd(b[2])+from_bcd(b[1]);v->clock_valid=true;
        }else v->clock_valid=false;
    }
}
static mb_action_t board_poll(mb_view_t *v,int64_t now)
{
    static bool raw,stable,armed;
    static int64_t changed,next_irq,next_clock,next_bat;
    bool key=!gpio_get_level(GPIO_NUM_0);
    if(!key)armed=true;
    if(raw!=key){raw=key;changed=now;}
    if(stable!=raw && now-changed>=25000){
        stable=raw;
        if(stable && armed)return ACT_VOL_DN;
    }
    uint8_t status,value;
    if(now>=next_irq && pwr_ready){
        next_irq=now+90000;
        if(reg_read(pmu,0x49,&status,1) && (status&8) && reg_write(pmu,0x49,8))return ACT_VOL_UP;
    }
    if(now>=next_clock){
        next_clock=now+1000000;
        board_clock(v);
    }
    if(now>=next_bat){
        next_bat=now+10000000;
        v->battery_valid=reg_read(pmu,0,&status,1) && (status&8) &&
                         reg_read(pmu,0xa4,&value,1) && value<=100;
        if(v->battery_valid)v->battery=value;
    }
    return ACT_NONE;
}
