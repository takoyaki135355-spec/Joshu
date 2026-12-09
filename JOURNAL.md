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


