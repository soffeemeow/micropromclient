cmake_minimum_required(VERSION 3.23)

project(micropromclient)

add_library(micropromclient SHARED)

target_sources(micropromclient
  PRIVATE
    metrics.c
    registry.c

  PUBLIC
    FILE_SET HEADERS
    FILES
      errors.h
      metrics.h
      registry.h
)
