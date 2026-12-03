#include "include/vm.h"
#include "include/page_alloc.h"
#include <cstring>
// KERNEL SPACE - VIRTUAL MEMORY
#define RAM_END 0x88000000ULL // Example: 128MB DRAM boundary
//initilize the virtual memory for the kernel itself

PageTable kernelPageTable;

extern "C" { //looks through the linker
    extern char _text_start[]; /* no int because int decays into dereferencing memory address and executing unwanted instructions in there */
    extern char _text_end[];
}

bool kvminit() {
    uint64_t ktext_flags = static_cast<uint64_t>(PTEFlags::Read) | static_cast<uint64_t>(PTEFlags::Execute);
    uint64_t kdata_flags = static_cast<uint64_t>(PTEFlags::Read) | static_cast<uint64_t>(PTEFlags::Write);
    
    const uintptr_t text_start_addr = reinterpret_cast<uintptr_t>(_text_start);
    const uintptr_t text_end_addr = reinterpret_cast<uintptr_t>(_text_end);

    //map uart for the kernel
    if (!map_page(kernelPageTable, 0x10000000ULL, 0x10000000ULL, kdata_flags)) { return false; }

    // 1. Map Kernel Code (.text): 0x80000000 to _text_end (Read + Execute)
    for (uintptr_t address = text_start_addr; address < text_end_addr; address += PAGE_SIZE) {
        if (!map_page(kernelPageTable, address, address, ktext_flags)) { return false; }
    }

    // 2. Map Kernel Data / RAM: _text_end to RAM_END (Read + Write)
    for (uintptr_t address = text_end_addr; address < RAM_END; address += PAGE_SIZE) {
        if (!map_page(kernelPageTable, address, address, kdata_flags)) { return false; }
    }
    return true;
}

bool map_page(PageTable& processTable, uintptr_t virtual_address, uintptr_t physical_address, uint64_t Flags) {
    // 0. Both addresses must refer to the beginning of a page.  The low
    // log2(PAGE_SIZE) bits hold the byte offset within that page.  They must
    // be zero; otherwise the address is unaligned and could map the wrong
    // page.  PAGE_SIZE - 1 masks exactly those offset bits:
    //
    //     address & (PAGE_SIZE - 1) == 0
    //
    // This rejects unaligned input instead of silently rounding it down or up,
    // which could map a different page than the caller requested.
    //
    // constexpr makes the mask a compile-time constant and requires
    // PAGE_SIZE - 1 to be evaluable at compile time.  Without constexpr, a
    // `const uintptr_t` would still be read-only, but its initializer could be
    // evaluated at runtime; the compiler might optimize it away, but the code
    // would not require that optimization.  `constexpr` documents and enforces
    // that this value is fixed during compilation.
    // Sv39 uses 4 KiB pages, so bits 0..11 are the page offset.
    constexpr unsigned int page_offset_bits = 12;
    constexpr uintptr_t page_offset_mask = (uintptr_t{1} << page_offset_bits) - 1;
    if ((virtual_address & page_offset_mask) != 0 ||
        (physical_address & page_offset_mask) != 0) {
        return false;
    }

    // 1. RISC-V Safety Check: W=1, R=0 is illegal
    bool is_write = Flags & static_cast<uint64_t>(PTEFlags::Write);
    bool is_read  = Flags & static_cast<uint64_t>(PTEFlags::Read);
    if (is_write && !is_read) return false;

    // 2. Traverse tree to get pointer to Level 0 PTE
    PageTableEntry* pte = walk(processTable, virtual_address, true);
    if (pte == nullptr) return false; // Out of memory

    // 3. Check if address is already mapped
    // have to convert enum class to uint64_t - it isnt a regular class
    // enum doesnt support bitwise logic like | so it needs a cast
    auto valid_bit = static_cast<uint64_t>(PTEFlags::Valid);
    if (pte->PTE & valid_bit) return false; 

    // 4. Construct entry and write through the Level 0 pointer
    uint64_t PPN = physical_address >> page_offset_bits;
    pte->PTE = (PPN << 10) | Flags | valid_bit;

    return true;
}

PageTableEntry* walk(PageTable& rootTable, uintptr_t virtual_address, bool alloc) {
    // PageTableEntry (PTE) is actually a pointer (instaed of a valid entry)
    // to a lower page table level
    PageTable* currentTable = &rootTable;
    auto tree_level = 2;
    while (tree_level > 0) { //slot is a ptr 
        auto VPN = extract_vpn(virtual_address, tree_level);
        auto PTE = currentTable->PTE[VPN];
        if (!(PTE.PTE & static_cast<uint64_t>(PTEFlags::Valid))) {
            if (alloc) {
                auto address = alloc_page();
                if (address == nullptr) return nullptr;

                std::memset(address, 0, PAGE_SIZE);

                auto physical_address = reinterpret_cast<uintptr_t>(address);
                auto newPPN = physical_address >> 12;
                auto valid_bit = static_cast<uint64_t>(PTEFlags::Valid);
                auto newPTE = (newPPN << 10) | valid_bit;
                currentTable->PTE[VPN].PTE = newPTE; //place new allocated entry
            }
            else { return nullptr; }
        }
        currentTable = reinterpret_cast<PageTable*>((currentTable->PTE[VPN].PTE >> 10) << 12); //mode down to lower page table
        tree_level--;
    }
    auto VPN0 = extract_vpn(virtual_address, 0);
    return &currentTable->PTE[VPN0];
}

bool enable_paging() {
    //flip the mmu switch - asm
    if (!kvminit()) return false;
    uint64_t satp_mode = 8ULL << 60; //only 4 needed bit for mode 8 of the sv39
    uintptr_t satp_input = satp_mode | reinterpret_cast<uintptr_t>(&kernelPageTable) >> 12;
    //satp input layout: 4b MODE | 16b ASID | 44b PFN
    //satp - supeervisor address translation protection
    //csrw - control status register write
    asm volatile("csrw satp, %0" : : "r"(satp_input)); //:-input, ::-output, :::registers(clobbers)
    asm volatile("sfence.vma zero, zero"); //TLB flush
    return true;
}