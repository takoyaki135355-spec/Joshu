---
title: "Joshu"
github: "https://github.com/takoyaki135355-spec/Joshu"
description: "Named after the Japanese word for assistant, Joshu is a smart home assistant that tracks time, weather, and can answer everyday questions using AI. It has two screens, a privacy mode, voice controls, adjustable settings, and more."
created_at: "2026-12-4"
total_time: "13h"
---

## December 4, 2026: Day 1

I cooked on the planning and pictures.
Made these myself!
![image](https://cdn.hackclub.com/01a24075-5a7d-7abf-8c91-8fa74d046043/2026-12-04_17-18-51.png)
![image](images/bannerimg2.png)

**Total time spent: 4h**

## December 5, 2026: Day 2

I was originally thinking of an e ink display, and using a battery inside, but I think its better if  use a normal screen for the main display and just plug it into wall power directly with an on/off switch.

I was set on the raspberry pi zero 2 w, but its out of stock EVERYWHERE so i switched it to an esp32-s3

I'm getting:
- speaker               []
- button x 3            []
- rotary encoder        [done]
- circular display      [done]
- main display          [Done]
- sbc                   [done]
- buck converter        []
- microphone            []
- power switch          [Done]

I also spent some time working on a startup image for the circular display (its my cat)
![image](https://cdn.hackclub.com/01a249cf-02bc-7acb-a356-908f5c400a73/paste-1796534630332.png)

**Total time spent: 5h**

## December 6, 2026: Day 3

Doing more part research today.
I decided instead of 3 buttons for vol+ vol- and privacy, ill controll vol with the dial, leaving only one mute button.
It turns out there are TOO MANY types of microphones, selecting the correct type required much more research than I had expected but i settled on the INMP441. luckily the rest wasnt too difficult.
I don't believe i'll need a buck converter if I drive power from a 5v regulated usbc breakout board.
The adafruit one has resistors in so i dont over voltage.
Unfortunatly the only supplier that carries it ships it to malaysia for rm88, THATS LIKE 10X THE PRICE OF THE BOARD
- speaker               [done]
- mute button           [done]
- rotary encoder        [done]
- circular display      [done]
- main display          [done]
- sbc                   [done]
- microphone            [done]
- power switch          [done]
- Buck converter        [done]

now im about done with that, ill start modeling.
![image](https://cdn.hackclub.com/01a24ea1-50fa-7d6e-97ef-974717903815/paste-1796615522457.png)
**Total time spent 6h**

## December 7, 2026: Day 4

I'll continue modeling, making brackets for the speaker and holes for the microphone.
![image](https://cdn.hackclub.com/01a25435-2bb7-78d2-9a7f-ff578843c2ee/paste-1796709098410.png)

I was only able to make space for the speaker today
**Total time spent: 0.5h**

## December 8, 2026: Day 5

I modeled space for the circular display
![image](https://cdn.hackclub.com/01a25436-fdcc-731a-aa45-44a4399e651f/paste-1796709219236.png)


now ill make space for the microphone
![image](https://cdn.hackclub.com/01a254f7-f6d5-770a-bc07-2312da867a26/paste-1796721865788.png)
![image](https://cdn.hackclub.com/01a254f8-57ed-76b7-b8dc-4ab9a4bcde63/paste-1796721890746.png)


ill also add magnets on the dial
![image](https://cdn.hackclub.com/01a254f6-1849-75ec-b2d9-ccf432aca8fc/paste-1796721742446.png)
![image](https://cdn.hackclub.com/01a254f6-6e58-7490-a60c-5c60979e23a9/paste-1796721765085.png)


adding magnets to the bom


switching the main screen size to 3.5" to make everything fit better


added space for new main display
![image](https://cdn.hackclub.com/01a25528-4e1c-70f7-afb8-395811085bf9/paste-1796725032707.png)


fixed speaker slots that broke when i resized the display
![image](https://cdn.hackclub.com/01a25529-0c6b-7872-89f9-bcac865fb93f/paste-1796725082020.png)


**Total time spent: 6h**

## December 14, 2026: Day 6

Gonna work on the code tdy,

added an sd card slot for images of the avatar.

i did el code

insane file tree

```.
├── BOM.csv
├── JOURNAL.md
├── LICENSE
├── README.md
├── code
│   ├── CMakeLists.txt
│   ├── README.md
│   ├── boards
│   │   └── joshu_firebeetle2_n16r8.json
│   ├── components
│   │   ├── joshu_app_api
│   │   │   ├── CMakeLists.txt
│   │   │   ├── app_registry.c
│   │   │   └── include
│   │   │       └── joshu_app.h
│   │   ├── joshu_apps
│   │   │   ├── CMakeLists.txt
│   │   │   ├── apps.c
│   │   │   ├── apps_internal.h
│   │   │   ├── assistant
│   │   │   │   └── assistant.c
│   │   │   ├── calendar
│   │   │   │   └── calendar.c
│   │   │   ├── clock
│   │   │   │   └── clock.c
│   │   │   ├── diagnostics
│   │   │   │   └── diagnostics.c
│   │   │   ├── include
│   │   │   │   └── joshu_apps.h
│   │   │   ├── music
│   │   │   │   └── music.c
│   │   │   ├── settings
│   │   │   │   └── settings.c
│   │   │   ├── smart_home
│   │   │   │   └── smart_home.c
│   │   │   ├── timers
│   │   │   │   └── timers.c
│   │   │   └── weather
│   │   │       └── weather.c
│   │   ├── joshu_audio
│   │   │   ├── CMakeLists.txt
│   │   │   ├── audio.c
│   │   │   ├── audio_convert.c
│   │   │   └── include
│   │   │       ├── joshu_audio.h
│   │   │       └── joshu_audio_convert.h
│   │   ├── joshu_board
│   │   │   ├── CMakeLists.txt
│   │   │   ├── include
│   │   │   │   ├── joshu_board.h
│   │   │   │   └── joshu_board_pins.h
│   │   │   └── joshu_board.c
│   │   ├── joshu_character
│   │   │   ├── CMakeLists.txt
│   │   │   ├── character_assets.c
│   │   │   ├── character_renderer.c
│   │   │   ├── character_state.c
│   │   │   └── include
│   │   │       └── joshu_character.h
│   │   ├── joshu_cloud_client
│   │   │   ├── CMakeLists.txt
│   │   │   ├── cloud_api.c
│   │   │   ├── cloud_protocol.c
│   │   │   └── include
│   │   │       ├── joshu_cloud_client.h
│   │   │       └── joshu_cloud_protocol.h
│   │   ├── joshu_config
│   │   │   └── CMakeLists.txt
│   │   ├── joshu_core
│   │   │   ├── CMakeLists.txt
│   │   │   ├── include
│   │   │   │   └── joshu_core.h
│   │   │   └── joshu_core.c
│   │   ├── joshu_diagnostics
│   │   │   ├── CMakeLists.txt
│   │   │   ├── diagnostics.c
│   │   │   └── include
│   │   │       └── joshu_diagnostics.h
│   │   ├── joshu_display
│   │   │   ├── CMakeLists.txt
│   │   │   ├── character_display.c
│   │   │   ├── display.c
│   │   │   ├── include
│   │   │   │   ├── joshu_display.h
│   │   │   │   └── joshu_panel.h
│   │   │   ├── main_display.c
│   │   │   └── panel_common.c
│   │   ├── joshu_events
│   │   │   ├── CMakeLists.txt
│   │   │   ├── include
│   │   │   │   └── joshu_events.h
│   │   │   └── joshu_events.c
│   │   ├── joshu_input
│   │   │   ├── CMakeLists.txt
│   │   │   ├── encoder_math.c
│   │   │   ├── include
│   │   │   │   ├── joshu_input.h
│   │   │   │   └── joshu_input_math.h
│   │   │   └── input.c
│   │   ├── joshu_network
│   │   │   ├── CMakeLists.txt
│   │   │   ├── cloud_session.c
│   │   │   ├── include
│   │   │   │   └── joshu_network.h
│   │   │   ├── network_internal.h
│   │   │   ├── provisioning.c
│   │   │   └── wifi_manager.c
│   │   ├── joshu_notifications
│   │   │   ├── CMakeLists.txt
│   │   │   ├── include
│   │   │   │   └── joshu_notifications.h
│   │   │   ├── notification_queue.c
│   │   │   └── notifications.c
│   │   ├── joshu_ota
│   │   │   ├── CMakeLists.txt
│   │   │   ├── include
│   │   │   │   └── joshu_ota.h
│   │   │   └── ota_manager.c
│   │   ├── joshu_state
│   │   │   ├── CMakeLists.txt
│   │   │   ├── include
│   │   │   │   └── joshu_state.h
│   │   │   └── joshu_state.c
│   │   ├── joshu_storage
│   │   │   ├── CMakeLists.txt
│   │   │   ├── backup.c
│   │   │   ├── include
│   │   │   │   ├── joshu_settings.h
│   │   │   │   └── joshu_storage.h
│   │   │   ├── sdcard.c
│   │   │   ├── settings_model.c
│   │   │   ├── settings_nvs.c
│   │   │   └── storage.c
│   │   ├── joshu_ui
│   │   │   ├── CMakeLists.txt
│   │   │   ├── include
│   │   │   │   ├── joshu_ui.h
│   │   │   │   ├── joshu_ui_draw.h
│   │   │   │   └── joshu_ui_navigation.h
│   │   │   ├── screens
│   │   │   │   ├── diagnostics.c
│   │   │   │   └── home.c
│   │   │   ├── ui.c
│   │   │   ├── ui_draw.c
│   │   │   ├── ui_font.c
│   │   │   ├── ui_internal.h
│   │   │   └── ui_navigation.c
│   │   └── joshu_voice
│   │       ├── CMakeLists.txt
│   │       ├── include
│   │       │   ├── joshu_vad.h
│   │       │   ├── joshu_voice.h
│   │       │   └── joshu_wakeword.h
│   │       ├── speech_output.c
│   │       ├── vad.c
│   │       ├── voice_session.c
│   │       └── wakeword.c
│   ├── generated
│   │   └── README.md
│   ├── include
│   │   ├── config.h
│   │   └── joshu
│   │       ├── app_config.h
│   │       └── version.h
│   ├── partitions.csv
│   ├── platformio.ini
│   ├── sdkconfig.defaults
│   ├── sdkconfig.joshu_firebeetle2_n16r8
│   ├── services
│   │   ├── README.md
│   │   ├── google_home_companion
│   │   │   └── README.md
│   │   └── joshu_backend
│   │       ├── README.md
│   │       ├── app
│   │       │   ├── __init__.py
│   │       │   ├── __pycache__
│   │       │   │   ├── __init__.cpython-314.pyc
│   │       │   │   ├── assistant.cpython-314.pyc
│   │       │   │   ├── config_backup.cpython-314.pyc
│   │       │   │   ├── device_auth.cpython-314.pyc
│   │       │   │   ├── diagnostics.cpython-314.pyc
│   │       │   │   ├── ota_manifest.cpython-314.pyc
│   │       │   │   ├── protocol.cpython-314.pyc
│   │       │   │   └── smart_home_bridge.cpython-314.pyc
│   │       │   ├── assistant.py
│   │       │   ├── config_backup.py
│   │       │   ├── device_auth.py
│   │       │   ├── diagnostics.py
│   │       │   ├── main.py
│   │       │   ├── ota_manifest.py
│   │       │   ├── protocol.py
│   │       │   ├── providers.py
│   │       │   ├── retry.py
│   │       │   ├── smart_home_bridge.py
│   │       │   └── voice_gateway.py
│   │       ├── openapi.yaml
│   │       ├── requirements.txt
│   │       └── tests
│   │           ├── __pycache__
│   │           │   └── test_protocol.cpython-314.pyc
│   │           └── test_protocol.py
│   ├── src
│   │   ├── CMakeLists.txt
│   │   └── main.cpp
│   ├── test
│   │   ├── README.md
│   │   ├── fixtures
│   │   │   └── character_manifest.example.json
│   │   ├── host
│   │   │   ├── Makefile
│   │   │   ├── build
│   │   │   │   ├── joshu_host_tests
│   │   │   │   └── joshu_host_tests.dSYM
│   │   │   │       └── Contents
│   │   │   │           ├── Info.plist
│   │   │   │           └── Resources
│   │   │   │               ├── DWARF
│   │   │   │               │   └── joshu_host_tests
│   │   │   │               └── Relocations
│   │   │   │                   └── aarch64
│   │   │   │                       └── joshu_host_tests.yml
│   │   │   ├── stubs
│   │   │   │   └── esp_err.h
│   │   │   ├── test_main.c
│   │   │   └── vendor
│   │   │       ├── cJSON.c
│   │   │       └── cJSON.h
│   │   └── tools
│   │       ├── __pycache__
│   │       │   └── test_avatar_pack.cpython-314.pyc
│   │       └── test_avatar_pack.py
│   └── tools
│       └── avatar_pack
│           ├── README.md
│           ├── __pycache__
│           │   └── build_avatar_pack.cpython-314.pyc
│           └── build_avatar_pack.py
├── gitignoretemplate.txt
└── images
    ├── avatar
    │   ├── bootimage.kra
    │   ├── bootimage.kra~
    │   └── idle
    ├── bannerimg2.png
    └── joshubanner.png

82 directories, 165 files
```

also working on some more art!
![image](https://cdn.hackclub.com/01a27473-8c33-71b3-b003-c55cf58cac77/paste-1797250057031.png)

**Total time spent: 9h**

## December 17, 2026: Day 7

Ill improve the code today

i added the apis

ill change the logic on how the api keys are fetched and stored

now im fixing the logic on the confused emote, it didn't stop displaying

made the only the privacy avatar show while in privacy mode

now ill draw all the avatar states

![confused](images/avatar/confused/frame_000.png)
![idle](images/avatar/idle/frame_000.png)
![listening](images/avatar/listening/frame_000.png)
![privacy](images/avatar/privacy/frame_000.png)
![sleep](images/avatar/sleep/frame_000.png)
![speaking](images/avatar/speaking/frame_000.png)
![startup](images/avatar/startup/frame_000.png)
![thinking](images/avatar/thinking/frame_000.png)
![wake](images/avatar/wake/frame_000.png)

all in a good days work

**Total time spent: 7h**

## December 18, 2026: Day 8

Today I started working on drawing the wiring diagram, 

I spent time double checking everything I need to ship,

I added a hole for the privacy button on the body and I added an sdcard reader to the assembly.

![image](./code/docs/wiring.svg)

**Total time spent: 3h**
