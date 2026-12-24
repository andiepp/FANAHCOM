/* The link's largest message on the Pico 2 W: two buffers of this size are in its 520 KB of RAM (the Arty and
   the Teensy take 65,000). The hello tells the IDE. */
#define LINK_MAX_PAYLOAD 8192u
#define LINK_MAX_COMMAND  0x0Cu      /* and WiFi (wifi.cpp) */
