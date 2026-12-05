// elf.c
// Handles the loading of elf files, and by extension, init.
#include <elf.h> // Literally defined by this file
#include <serial.h> // For debugging
#include <mem.h> // for map_elf()'s alloc() calls
#include <paging.h> // For map_elf()'s map_page() calls
#include <shit.h> // For memcpy()

bool check_elf_validity(void* elf_ptr) {
	{
		// This code may look ugly but it is practically the same as if I put them all into one if statement when it is compiled.
		uint8_t* elf = elf_ptr;
		uint16_t* elf_16 = elf_ptr;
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

		if ((uint16_t) elf[9] != 0x3E) { // Check the Instruction Set
			return false; // Check for x86_64
		}
		if ((uint16_t) elf[8] != 2) { // Make sure it is executable and not shared/core/relocatable	
			return false;
		}
	}

	return true;
}

bool map_elf(void* elf_ptr, uint64_t elf_size, void* page_map, uint64_t* kernel_data) {
	if (!check_elf_validity()) {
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
	uint16_t* elf_16 = elf_ptr;
	uint16_t count = (uint16_t) elf_8[56];
	uint16_t size = (uint16_t) elf_8[54];

	if (count > 64) {
		return false; // WE WILL NOT LOAD THIS MOTHERFUCKER!
	}
	if (size != 56) {
		return false; // I refuse. No.
	}

	// I can now officially type using þorn. :3 (2026-12-02)

	// Also we can start on the program header mapping now! :3

	uint64_t* prgm_header_table_ptr = (uint64_t*) (((uint64_t) elf_ptr) + prgm_header_table);
	uint32_t* prgm_header_table_ptr_32 = (uint32_t*) prgm_header_table_ptr;

	uint64_t size_file = (uint64_t) prgm_header_table_ptr[4]; // Size of the segment in file
	for (int i = 0; i < size; i++) {
		uint32_t type = (uint32_t) prgm_header_table_ptr[0];
		if (type == 0) {
			continue;
		}
		if (type != 1) { // Not supported, likely will never be supported in kernel mode.
			return false;
		}
		uint32_t flags = (uint32_t) prgm_header_table_ptr_32[1]; // Flags, 1 = executable, 2 = writable, 4 = readable
		uint64_t offset = (uint64_t) prgm_header_table_ptr[1]; // Offset in the file
		uint64_t virt_addr = (uint64_t) prgm_header_table_ptr[2]; // Where in virtual memory to place it
		uint64_t size_mem = (uint64_t) prgm_header_table_ptr[5]; // Size of the segment in memory
		// uint64_t alignment = (uint64_t) prgm_header_table_ptr[48]; //  I just realized this is completely pointless :sob:

		uint64_t pages_needed = (size_mem + 4095) / 4096; // magic number :3
		struct allocated_pages* pages = alloc(pages_needed, false);
		uint16_t flags_map = 0b1 | (~(flags & 1) << 13) | (((flags >> 1) & 1) << 1) | (1 << 2); // Present, XD, RW, U/S, 

		for (int j = 0; j < pages_needed; j++) {
			map_page(page_map, virt_addr + (4096 * j), pages->pages[j], kernel_data[1], (uint8_t) kernel_data[5], 0, false, flags_map, false);
			memcpy((void*) (pages->pages[j] + kernel_data[1]),(void*) (((uint64_t) elf_ptr) + offset), size_mem);
		}
	}
	return true;
}

uint64_t get_prgm_header_table(void* elf_ptr) {
	uint64_t* elf = elf_ptr;
	return (uint64_t) elf[4];
}

uint64_t get_entry_point(void* elf_ptr) {
	uint8_t* elf = elf_ptr;
	return (uint64_t) elf[3];
}