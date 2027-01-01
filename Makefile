ROOT_DIR := $(CURDIR)
PIO_CANDIDATES := $(wildcard $(ROOT_DIR)/.venv/bin/pio $(ROOT_DIR)/.venv/Scripts/pio.exe)
PIO := $(if $(PIO_CANDIDATES),$(firstword $(PIO_CANDIDATES)),$(ROOT_DIR)/.venv/bin/pio)
APP_VERSION := $(shell sed -n 's/^app=//p' "$(ROOT_DIR)/VERSION")

export PLATFORMIO_CORE_DIR := $(ROOT_DIR)/.platformio

.DEFAULT_GOAL := help
.PHONY: help setup bios-build bios-flash bios-flash-clean app-build app-flash monitor test clean check-env

help:
	@echo "LIFEFRAME v$(APP_VERSION) — доступные команды:"
	@echo "  make setup            — развернуть локальное окружение (.venv + .platformio)"
	@echo "  make bios-build       — собрать BIOS (раздел factory)"
	@echo "  make bios-flash       — прошить BIOS в factory (сохраняет Wi-Fi и Admin Password в NVS)"
	@echo "  make bios-flash-clean — полная очистка Flash + чистая установка BIOS"
	@echo "  make app-build        — собрать основную прошивку LIFEFRAME (ota_0 / .bin для OTA)"
	@echo "  make app-flash        — прошить приложение по USB-C в раздел ota_0"
	@echo "  make monitor          — открыть Serial-монитор (115200)"
	@echo "  make test             — запустить автотесты календаря"
	@echo "  make clean            — очистить артефакты сборки"

check-env:
	@test -x "$(PIO)" || { echo "Окружение не настроено. Сначала выполните: make setup"; exit 1; }

setup:
	./setup.sh

bios-build: check-env
	"$(PIO)" run -d firmware -e bios

bios-flash:
	./flash_bios.sh --keep

bios-flash-clean:
	./flash_bios.sh --clean

app-build:
	./build_app.sh

app-flash: check-env
	"$(PIO)" run -d firmware -e app -t upload

monitor: check-env
	"$(PIO)" device monitor -d firmware -e bios -b 115200

test:
	@tmp="$$(mktemp)"; \
	c++ -std=c++17 -Wall -Wextra -Ifirmware/src/app -Ifirmware/src firmware/src/app/calendar.cpp firmware/test/test_calendar.cpp -o "$$tmp" && "$$tmp"; \
	rc=$$?; rm -f "$$tmp"; exit $$rc

clean: check-env
	"$(PIO)" run -d firmware -e bios -t clean
	"$(PIO)" run -d firmware -e app -t clean
	rm -rf dist
