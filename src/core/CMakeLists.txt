# engine_api.c — C medzivrstva (hlavičky enginu sú C, C++ ich nevidí); bez Qt, aby ju
# mohol použiť aj kdeisit-server
add_library(kdeisit_api STATIC engine_api.c engine_api.h)
set_target_properties(kdeisit_api PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(kdeisit_api PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kdeisit_api PRIVATE kdeisit_engine)

if(NOT KDEISIT_SERVER_ONLY)
    add_library(kdeisit_core STATIC database.cpp database.h)
    set_target_properties(kdeisit_core PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
    target_include_directories(kdeisit_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(kdeisit_core PUBLIC Qt6::Core PRIVATE kdeisit_api)
endif()
