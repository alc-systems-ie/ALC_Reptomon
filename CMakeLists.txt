cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(alc_room_master)

target_sources(app PRIVATE
  src/main.cpp
  src/app.cpp
  src/ble_auth_peripheral.cpp
  src/sound.cpp
  src/light.cpp
  src/climate.cpp
)
