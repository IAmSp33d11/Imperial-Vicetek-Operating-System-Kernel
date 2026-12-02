// I should probably put stuff up here
// boot.c
// Handles the booting process
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limine.h>
#include <shit.h>
#include <mem.h>
#include <serial.h>
#include <stdarg.h>
#include <asm.h>
#include <paging.h>
#include <elf.h>

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

// The Limine requests can be placed anywhere, but it is important that
// the compiler does not optimise them away, so, usually, they should
// be made volatile or equivalent, _and_ they should be accessed at least
// once or marked as used with the "used" attribute as done here.

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 4
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_executable_address_request addr_request = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID,
    .revision = 0
};


__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;



extern void enable_shit(void); // src/kernel/boot/funcs.s
void create_gdt(); // src/kernel/boot/gdt.c
extern void idt_init(void); // src/kernel/boot/idt.c
extern void syscall_stub(void); // src/kernel/other/syscall.s
extern int check_shit(void); // src/kernel/boot/funcs.s
extern void enable_sse(void); // src/kernel/boot/funcs.s
extern uint8_t check_phys_addr_size(void); // src/kernel/boot/funcs.s


__attribute__((noreturn))
void bootup(void);
__attribute__((noreturn))
void bootup_cont(uint64_t* kernel_data); 



void bootup(void) {
    // Ensure the bootloader actually understands our base revision (see spec).
    if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) {
        hcf();
    }

    // Ensure we got a framebuffer.
    if (framebuffer_request.response == NULL
     || framebuffer_request.response->framebuffer_count < 1) {
        hcf();
    }

    // Fetch the first framebuffer.
    struct limine_framebuffer *framebuffer = framebuffer_request.response->framebuffers[0];
    init_serial();



    // Get the HHDM
    if (hhdm_request.response == NULL) {
        fill(framebuffer, 0x00FF0000);
        hcf();
    }
    uint64_t hhdm = hhdm_request.response->offset;


    // Get the memmap
    struct limine_memmap_response *memmap_response = memmap_request.response;
    if (memmap_response == NULL) {
        fill(framebuffer, 0x00FF0000);
        hcf();
    }
    
    // enable_sse();


    void* init_addr;
    uint64_t init_size;
    for (uint64_t i = 0; i < module_request.response->module_count; i++) {
        struct limine_file *file = module_request.response->modules[i];
        if (strcmp(file->path, "INIT")) {
            init_addr = file->address;
            init_size = file->size;
            continue;
        }
    }
    
    void *bitmap;
    { // Force gcc to make temp go out of scope
        uint16_t temp = 0;
        bitmap = create_bitmap(memmap_response, hhdm, &temp);
        finish_bitmap(memmap_response, bitmap, temp);
    }


    // Attempt to allocate a single page.
    printf("Attempting to allocate a page!\nHHDM: %ux\n", hhdm);
    void* page1 = alloc(100, false);
    printf("We attempted to allocate a page! Got a structure located at 0x%p!\n", page1);

    struct allocated_pages *out = page1;
    
    printf("Amount of entries: %udl\n", out->entry_count);
    free(out);


    printf("Creating Global Descriptor Table!\n");
    create_gdt();
    printf("Successfully created GDT!\nAttempting to create IDT!\n");
    idt_init();
    printf("Successfully created IDT!\n");


    // Make sure we support this cpu
    int supported = check_shit();

    if (supported != 1) {
        printf("This computer is unsupported, for one reason or another.\n");
        fill(framebuffer, 0x0000FF00); 
        hcf(); // FUCK
    }

    // Enable our features we are gonna use
    enable_shit();


    // uint64_t ram = get_total_ram(memmap_response);
    
    // double mib = bytes_to_mib(ram);
    // printf("Total ram: %f MiB\n", mib);
    // ram = get_usable_ram(memmap_response);
   //  mib = bytes_to_mib(ram);
    // printf("Usable ram: %f MiB\n", mib);


    // prepare a second stack (this will not be freed)
    struct allocated_pages *stack = alloc(4, true);
    if (stack == NULL) {
        printf("Well we were unable to allocate 16KiB of consecutive memory for a stack\n");
        hcf();
    }
    uint64_t rsp = stack->pages[0] + hhdm + 0x4000;
    printf("%uxl\n", rsp);
    memset((uint8_t*) stack, 0, 0x4000);

    char* string = get_cpu_name();
    printf("%s\n", string);
    free_addr(string);


    // Stuff for ring 3
    uint64_t efer = rdmsr(0xC0000080); // IA32_EFER
    efer |= 0b1; // Set bit 0 for Syscall
    efer |= (0b1 << 11); // Set bit 11 for XD
    wrmsr(0xC0000080, efer); // IA32_EFER


    
    { // Make temp go out of scope so GCC reuses its memory
        uint64_t temp = 0x10LL << 48; // Set to usermode data segment - 0x8;
        wrmsr(0xC0000081, temp); // IA32_STAR
    }

    wrmsr(0xC0000082, (uint64_t) syscall_stub); // IA32_LSTAR
    wrmsr(0xC0000084, 1 << 9); // IA32_SFMASK
    printf("Setup GS\n");
    // Setup GS and point it to a kernel data page.
    uint64_t* kernel_data = alloc_page(); // This will not be freed.
    kernel_data[0] = rsp; // the stack
    kernel_data[1] = hhdm; // the higher half direct map
    kernel_data[2] = (uint64_t) framebuffer; // pointer to the framebuffer
    kernel_data[3] = (uint64_t) memmap_response; // Pointer to the memory map

    // Get the physical address of the kernel

    if (addr_request.response != NULL) {
        kernel_data[4] = addr_request.response->physical_base;
    } else {
        printf("Somehow addr_request is null so wtf.\n");
        hcf();
    }
    
    
    wrmsr(0xC0000102, (uint64_t) kernel_data); // IA32_KERNEL_GS_BASE
    printf("The amount of physical address bits we have are %udb\n", check_phys_addr_size());
    kernel_data[5] = (uint64_t) check_phys_addr_size();
    kernel_data[6] = (uint64_t) init_addr;

    { // Setup PAT and in an area the compiler will reclaim.
        uint8_t temp[8] = {0, 4, 6, 5, 6, 1, 0};
        uint64_t val;
        memcpy(&val, temp, 8);
        wrmsr(0x277, val);
    }
    printf("We have setup PAT.\n");

    void* page_map = make_page_map(kernel_data);
    printf("Successfully created a page map!\n0x%uxl\n", (uint64_t) page_map);
    switch_page_map(page_map, hhdm);
    printf("We successfully changed our page map!\n");

    bootup_cont(kernel_data);
}


void bootup_cont(uint64_t* kernel_data) {
    struct limine_framebuffer *framebuffer = framebuffer_request.response->framebuffers[0];
    fill(framebuffer, 0x00ffc5de);

    printf("Checking if init.elf is valid!\n%s\n", (check_elf_validity((void*) kernel_data[6])) ? "It is valid!\n" : "It is not valid!\n");
    hcf();
}