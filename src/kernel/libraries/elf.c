// elf.c
// Handles the loading of elf files, and by extension, init.
#include <elf.h> // Literally defined by this file
#include <serial.h> // For debugging

bool check_elf_validity(void* elf_ptr) {
	{
		// This code may look ugly but it is practically the same as if I put them all into one if statement when it is compiled.
		uint8_t* elf = elf_ptr;
		if (elf[0] != 0x7F) { // Magic Number
			return false;
		}
		if (elf[1] != 'E' || elf[2] != 'L' || elf[3] != 'F') { // ELF
			return false;
		}
		if (elf[4] != 2) { // 32/64 bit
			return false;	
		}
		if (elf[5] != 1) { // Endianness
			return false;
		}
		if (elf[7] != 0) { // ABI (we use Sys V)
			return false;
		}

		if ((uint16_t) elf[18] != 0x3E) { // Check the Instruction Set
			return false; // Check for x86_64
		}
		if ((uint16_t) elf[16] != 2) { // Make sure it is executable and not shared/core/relocatable	
			return false;
		}
	}

	return true;
}

bool map_elf(void* elf_ptr, uint64_t elf_size) {
	if (!check_elf_validity) {
		return false; // It's invalid
	}

	uint64_t prgm_header_table =  get_prgm_header_table(elf_ptr);
	if (prgm_header_table > elf_size) {
		return false; // The elf is invalid
	}

	// Check the entry point for the caller
	if (get_entry_point(elf_ptr) > elf_size) {
		return false; // Guess what! It's Invalid!!
	}

	uint8_t* elf_8 = elf_ptr;
	uint16_t count = (uint16_t) elf_8[56];
	uint16_t size = (uint16_t) elf_8[54];

	if (count > 64) {
		return false; // WE WILL NOT LOAD THIS MOTHERFUCKER!
	}
	if (size != 56) {
		return false; // I refuse. No.
	}

	
}

uint64_t get_prgm_header_table(void* elf_ptr) {
	uint8_t* elf = elf_ptr;
	return (uint64_t) elf[32];
}

uint64_t get_entry_point(void* elf_ptr) {
	uint8_t* elf = elf_ptr;
	return (uint64_t) elf[24];
}