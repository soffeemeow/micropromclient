cmake_minimum_required(VERSION 3.23)

project(micropromclient)

add_executable(micropromclient-example)

target_sources(micropromclient-example
  PRIVATE
    main.c
)

target_link_libraries(micropromclient-example
  PRIVATE
    micropromclient
)
