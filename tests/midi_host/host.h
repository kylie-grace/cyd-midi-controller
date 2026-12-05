#pragma once
#include <cassert>
#include <cstdint>
#include <vector>
#include "midi_host.h"
#define CFG_TUH_ENABLED 1
#define CFG_TUH_MIDI 1
#define CFG_TUH_MIDI_TX_BUFSIZE 64
#define USB_PHY_CTRL_OTG 1
#define USB_PHY_TARGET_INT 2
#define USB_OTG_MODE_HOST 3
#define USB_PHY_SPEED_UNDEFINED 0
#define TUSB_ROLE_HOST 1
#define TUSB_SPEED_FULL 2
#define ESP_OK 0
using usb_phy_handle_t=void*;
struct usb_phy_config_t { int controller=0,target=0,otg_mode=0,otg_speed=0; };
struct tusb_rhport_init_t { int role=0,speed=0; };
struct tuh_midi_mount_cb_t { uint8_t daddr,bInterfaceNumber,rx_cable_count,tx_cable_count; };
extern "C" void tuh_midi_mount_cb(uint8_t,const tuh_midi_mount_cb_t*);
extern "C" void tuh_midi_umount_cb(uint8_t);
extern "C" void tuh_midi_tx_cb(uint8_t,uint32_t);
inline bool fakeHost=false,fakeDevice=false,fakeMounted[2]={},fakeAccept=true;
inline bool fakeInit=true,fakePartialInit=false,fakeDeinit=true;
inline int fakePhyCreate=ESP_OK,fakePhyDelete=ESP_OK;
inline unsigned phyCreates=0,phyDeletes=0,hostInits=0,hostDeinits=0,polls=0,flushes=0,reads=0;
inline std::vector<cydmidiusb::Packet> accepted;
inline bool tuh_inited() { return fakeHost; }
inline bool tud_inited() { return fakeDevice; }
inline int usb_new_phy(const usb_phy_config_t* config,usb_phy_handle_t* handle) {
    assert(config->controller==USB_PHY_CTRL_OTG && config->target==USB_PHY_TARGET_INT && config->otg_mode==USB_OTG_MODE_HOST);
    ++phyCreates;
    if(fakePhyCreate==ESP_OK) *handle=reinterpret_cast<void*>(uintptr_t(1));
    return fakePhyCreate;
}
inline int usb_del_phy(usb_phy_handle_t handle) { assert(handle); ++phyDeletes; return fakePhyDelete; }
inline bool tuh_rhport_init(uint8_t port,const tusb_rhport_init_t* init) {
    assert(port==0 && init->role==TUSB_ROLE_HOST && init->speed==TUSB_SPEED_FULL);
    ++hostInits; fakeHost=fakeInit||fakePartialInit; return fakeInit;
}
inline bool tuh_deinit(uint8_t port) {
    assert(port==0); ++hostDeinits;
    if(fakeDeinit) { fakeHost=false; fakeMounted[0]=fakeMounted[1]=false; }
    return fakeDeinit;
}
inline void tuh_task_ext(uint32_t wait,bool inIsr) { assert(wait==0 && !inIsr); ++polls; }
inline bool tuh_midi_mounted(uint8_t index) { assert(index<2); return fakeMounted[index]; }
inline uint8_t tuh_midi_get_tx_cable_count(uint8_t index) { assert(index<2); return fakeMounted[index]?1:0; }
inline uint32_t tuh_midi_packet_read_n(uint8_t index,uint8_t*,uint32_t bytes) {
    assert(index<2 && bytes==64); ++reads; return 0;
}
inline uint32_t tuh_midi_write_flush(uint8_t index) { assert(index<2); ++flushes; return 0; }
inline bool tuh_midi_packet_write(uint8_t index,const uint8_t* bytes) {
    assert(index<2);
    if(!fakeAccept) return false;
    accepted.push_back({{bytes[0],bytes[1],bytes[2],bytes[3]}});
    return true;
}
