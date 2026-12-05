#ifndef IMAGE_CC2510_SPI_FLASH_H
#define IMAGE_CC2510_SPI_FLASH_H

#include <stdint.h>

#define SPI_FLASH_SECTOR_BYTES 4096u

uint8_t spi_flash_open(void);
void spi_flash_close(void);
uint8_t spi_flash_read(uint32_t address, __xdata uint8_t *bytes, uint8_t length);
uint8_t spi_flash_program(uint32_t address, const __xdata uint8_t *bytes, uint8_t length);
uint8_t spi_flash_erase_sector(uint32_t address);

#endif
