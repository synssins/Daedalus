# The panel's engine as a PC program without a window: the board's own js.c and pic.c, the same LVGL and the same
# JavaScript runtime, with sim/ standing in for the chip. Needs the board's components fetched once (an idf.py build
# of esp32/ does that) and cJSON from ESP-IDF (IDF_PATH).
cmake_minimum_required(VERSION 3.16)
project(daedalus_sim C)
set(LV ${CMAKE_SOURCE_DIR}/../managed_components/lvgl__lvgl)
set(QJS ${CMAKE_SOURCE_DIR}/../managed_components/espressif__quickjs-ng/quickjs-ng)
if(NOT IDF_JSON)
  set(IDF_JSON $ENV{IDF_PATH}/components/json/cJSON)
endif()
file(GLOB_RECURSE LV_SRC ${LV}/src/*.c)
add_executable(daedalus_sim main.c net.c compat.c ../main/js.c ../main/pic.c ../main/card.c ${IDF_JSON}/cJSON.c ${LV_SRC}
  ${QJS}/quickjs.c ${QJS}/libregexp.c ${QJS}/libunicode.c ${QJS}/dtoa.c)
target_include_directories(daedalus_sim PRIVATE . compat ../main ${LV} ${QJS} ${IDF_JSON})
target_compile_definitions(daedalus_sim PRIVATE LV_CONF_INCLUDE_SIMPLE _GNU_SOURCE QUICKJS_NG_BUILD)
target_compile_options(daedalus_sim PRIVATE -O2 -w)
target_link_libraries(daedalus_sim PRIVATE curl m pthread ws2_32)
