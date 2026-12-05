# vývojársky nástroj na meranie enginu — neinštaluje sa ani nebalí
add_executable(kdeisit-cli main.cpp)
target_compile_definitions(kdeisit-cli PRIVATE KDEISIT_VERSION="${PROJECT_VERSION}")
target_link_libraries(kdeisit-cli PRIVATE kdeisit_core)
