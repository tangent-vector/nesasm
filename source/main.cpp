// Copyright 2025 Theresa Foley. All rights reserved.

//
// This file implements the top-level entry point for
// the "assembler" application.
//

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <vector>

namespace INESFileFormat
{
    static const size_t kPRGChunkSize = 16 * 1024;
    static const size_t kCHRChunkSize = 16 * 1024;

    /// Header for an iNES-format file.
    struct Header
    {
        uint8_t magic[4];
        uint8_t prgROMChunkCount;
        uint8_t chrROMChunkCount;
        uint8_t flags[5];
        uint8_t padding[5];
    };

    enum class MapperID
    {
        NROM = 0,
    };

    enum class NametableArrangement
    {
        Vertical = 0,
        Horizontal = 1,
    };
}

enum class AddressSpace
{
    CPU,
    PPU,
    File,
};

class Symbol;

class Block
{
public:
    Block()
    {
    }

    Block(size_t size)
    {
        addData(nullptr, size);
    }

    Block(void const* data, size_t size)
    {
        addData(data, size);
    }

    size_t getSize()
    {
        return _data.size();
    }

    void addData(void const* data, size_t dataSize)
    {
        auto oldSize = getSize();
        auto newSize = oldSize + dataSize;
        _data.resize(newSize, 0);

        if (data)
        {
            memcpy(_data.data() + oldSize, data, dataSize);
        }
    }

    void emitAbsoluteAddress16(Symbol* targetSymbol);

    void emitAbsoluteAddress16(Block* target)
    {
        auto offsetInDataToWrite = getSize();
        addData(nullptr, sizeof(uint16_t));

        Fixup fixup;
        fixup.type = Fixup::Type::Absolute16;
        fixup.offsetInDataToWrite = offsetInDataToWrite;
        fixup.targetBlock = target;
        _fixups.push_back(fixup);
    }

    void emitRelativeAddress8(Block* target)
    {
        auto offsetInDataToWrite = getSize();
        addData(nullptr, sizeof(uint8_t));

        Fixup fixup;
        fixup.type = Fixup::Type::Relative8;
        fixup.offsetInDataToWrite = offsetInDataToWrite;
        fixup.targetBlock = target;
        _fixups.push_back(fixup);
    }

    void writeTo(FILE* stream);

    void computeFinalAddresses(uint16_t address)
    {
        _address = address;
    }

    uint64_t getAddress()
    {
        return _address;
    }

private:
    std::vector<uint8_t> _data;

    struct Fixup
    {
        enum class Type
        {
            Absolute16,
            Relative8,
        };

        Type type;
        uint64_t offsetInDataToWrite;
        Block* targetBlock;
    };

    std::vector<Fixup> _fixups;
    uint64_t _address = ~uint64_t(0);

    void _applyFixups();
    void _applyFixup(Fixup const& fixup);
};

class Symbol
{
public:
    size_t getSize()
    {
        size_t size = 0;
        for (auto item : _blocks)
            size += item->getSize();
        return size;
    }

    Block* addBlock()
    {
        Block* block = new Block();
        addBlock(block);
        return block;
    }

    void addBlock(Block* block)
    {
        _blocks.push_back(block);
    }

    void addData(void const* data, size_t size)
    {
        getLastBlock()->addData(data, size);
    }

    void emitAbsoluteAddress16(Symbol* target)
    {
        getLastBlock()->emitAbsoluteAddress16(target);
    }

    void emitAbsoluteAddress16(Block* target)
    {
        getLastBlock()->emitAbsoluteAddress16(target);
    }

    void emitRelativeAddress8(Block* target)
    {
        getLastBlock()->emitRelativeAddress8(target);
    }

    void writeTo(FILE* stream)
    {
        for (auto item : _blocks)
            item->writeTo(stream);
    }

    void computeFinalAddresses(uint64_t address)
    {
        _address = address;

        size_t safeBlockAddress = address;
        for (auto block : _blocks)
        {
            auto blockAddress = uint16_t(safeBlockAddress);
            if (blockAddress != safeBlockAddress)
                throw 99;

            block->computeFinalAddresses(blockAddress);
            safeBlockAddress += block->getSize();
        }
    }

    uint64_t getAddress()
    {
        return _address;
    }

    Block* getFirstBlock()
    {
        if (_blocks.size() != 0)
            return _blocks.front();

        return addBlock();
    }

    Block* getLastBlock()
    {
        if (_blocks.size() != 0)
            return _blocks.back();

        return addBlock();
    }

private:
    std::vector<Block*> _blocks;
    uint64_t _address = ~uint64_t(0);
};

void Block::emitAbsoluteAddress16(Symbol* targetSymbol)
{
    emitAbsoluteAddress16(targetSymbol->getFirstBlock());
}

void Block::writeTo(FILE* stream)
{
    _applyFixups();

    fwrite(_data.data(), 1, _data.size(), stream);
}

void Block::_applyFixups()
{
    for (auto fixup : _fixups)
    {
        _applyFixup(fixup);
    }
}

void Block::_applyFixup(Fixup const& fixup)
{
    auto addressValOffsetInBlock = fixup.offsetInDataToWrite;

    uint8_t* addressValDataPtr = _data.data() + addressValOffsetInBlock;

    uint64_t blockAbsoluteAddress = getAddress();
    uint64_t addressValAbsoluteAddress = blockAbsoluteAddress + addressValOffsetInBlock;

    uint64_t targetAbsoluteAddress = fixup.targetBlock->getAddress();

    switch (fixup.type)
    {
    default:
        throw 99;

    case Fixup::Type::Relative8:
    {
        // A relative offset read from the instruction stream is
        // applied to the PC value *after* the offset has been
        // read, so it needs to be relative to the value the
        // PC will be at after treading this byte.
        //
        uint64_t afterAddressValAbsoluteAddress = addressValAbsoluteAddress + 1;

        int64_t safeOffset = int64_t(targetAbsoluteAddress) - int64_t(afterAddressValAbsoluteAddress);
        int8_t offset = int8_t(safeOffset);

        if (offset != safeOffset)
        {
            throw 99;
        }

        addressValDataPtr[0] = uint8_t(offset);
    }
    break;

    case Fixup::Type::Absolute16:
        addressValDataPtr[0] = uint8_t(targetAbsoluteAddress & 0xFF);
        addressValDataPtr[1] = uint8_t((targetAbsoluteAddress >> 8) & 0xFF);
        break;
    }
}

struct AbsoluteAddress
{
public:
    AbsoluteAddress(uint16_t value)
        : _value(value)
    {
    }

    uint16_t getValue() { return _value; }

private:
    uint16_t _value;
};

static const auto PPU_CTRL = AbsoluteAddress(0x2000);
static const auto PPU_MASK = AbsoluteAddress(0x2001);
static const auto PPU_STATUS = AbsoluteAddress(0x2002);

static const auto APU_4000 = AbsoluteAddress(0x4000);
static const auto APU_4002 = AbsoluteAddress(0x4002);
static const auto APU_4003 = AbsoluteAddress(0x4003);
static const auto APU_4015 = AbsoluteAddress(0x4015);

enum class XRegisterTag { X };
static const auto X = XRegisterTag::X;

struct AbsoluteAddressPlusX
{
public:
    AbsoluteAddressPlusX(AbsoluteAddress address)
        : _address(address)
    {
    }

    AbsoluteAddress getAddress() { return _address; }

private:
    AbsoluteAddress _address;
};

AbsoluteAddressPlusX operator+(AbsoluteAddress left, XRegisterTag right)
{
    return AbsoluteAddressPlusX(left);
}

class Function : public Symbol
{
public:
    Block* emitLabel()
    {
        return addBlock();
    }

    void emitUInt8(uint8_t value)
    {
        addData(&value, sizeof(value));
    }

    void emitUInt16(uint16_t value)
    {
        emitUInt8(uint8_t(value & 0xFF));
        emitUInt8(uint8_t((value >> 8) & 0xFF));
    }

    void emitOpcode(uint8_t opcode)
    {
        emitUInt8(opcode);
    }

    void emitImmediateValue8(uint8_t value)
    {
        emitUInt8(value);
    }

    void emitAbsoluteAddress16(Block* block)
    {
        Symbol::emitAbsoluteAddress16(block);
    }

    void emitAbsoluteAddress16(Symbol* symbol)
    {
        Symbol::emitAbsoluteAddress16(symbol);
    }

    void emitAbsoluteAddress16(AbsoluteAddress address)
    {
        uint16_t value = address.getValue();
        emitUInt16(value);
    }

    void emitAbsoluteAddress16(AbsoluteAddressPlusX operand)
    {
        emitAbsoluteAddress16(operand.getAddress());
    }

    void emitRTI()
    {
        emitOpcode(0x40);
    }

    void emitBIT(AbsoluteAddress address)
    {
        emitOpcode(0x2C);
        emitAbsoluteAddress16(address);
    }

    void emitBNE(Block* destination)
    {
        emitOpcode(0xD0);
        emitRelativeAddress8(destination);
    }

    void emitBPL(Block* destination)
    {
        emitOpcode(0x10);
        emitRelativeAddress8(destination);
    }

    void emitJMP(Block* destination)
    {
        emitOpcode(0x4C);
        emitAbsoluteAddress16(destination);
    }

    void emitSEI()
    {
        emitOpcode(0x78);
    }

    void emitCLD()
    {
        emitOpcode(0xD8);
    }

    void emitLDX(uint8_t value)
    {
        emitOpcode(0xA2);
        emitImmediateValue8(value);
    }

    void emitTXS()
    {
        emitOpcode(0x9A);
    }

    void emitINX()
    {
        emitOpcode(0xE8);
    }

    void emitSTA(AbsoluteAddress destinationAddress)
    {
        emitOpcode(0x8D);
        emitAbsoluteAddress16(destinationAddress);
    }

    void emitSTA(AbsoluteAddressPlusX destinationAddress)
    {
        emitOpcode(0x9D);
        emitAbsoluteAddress16(destinationAddress);
    }

    void emitSTX(AbsoluteAddress address)
    {
        emitOpcode(0x8E);
        emitAbsoluteAddress16(address);
    }

    void emitTXA()
    {
        emitOpcode(0x8A);
    }

    void emitLDA(uint8_t value)
    {
        emitOpcode(0xA9);
        emitImmediateValue8(value);
    }

private:
};

/// Represents a segment of memory that we expect
/// to see loaded at a particular known base address
/// in a certain address space.
///
class Segment
{
public:
    Segment(AddressSpace addressSpace,
        uint64_t baseAddressOnLoad,
        uint64_t size)
        : _addressSpace(addressSpace)
        , _baseAddressOnLoad(baseAddressOnLoad)
        , _size(size)
    {}

    uint64_t getSize()
    {
        return _size;
    }

    void addSymbol(Symbol* symbol)
    {
        _symbols.push_back(symbol);
    }

    Symbol* addSymbol()
    {
        Symbol* symbol = new Symbol();
        addSymbol(symbol);
        return symbol;
    }

    void addData(void const* data, size_t size)
    {
        auto symbol = addSymbol();
        symbol->addData(data, size);
    }

    template<typename T>
    void addData(T const& value)
    {
        addData(&value, sizeof(value));
    }

    void emitAbsoluteAddress16(Symbol* target)
    {
        auto symbol = addSymbol();
        symbol->emitAbsoluteAddress16(target);
    }

    void writeTo(FILE* stream)
    {
        uint64_t dataSize = 0;

        for (auto symbol : _symbols)
        {
            symbol->writeTo(stream);
            dataSize += symbol->getSize();
        }

        auto paddingRequired = _size - dataSize;
        for (uint64_t i = 0; i < paddingRequired; ++i)
            fputc(0, stream);
    }

    void computeFinalAddresses()
    {
        uint64_t address = _baseAddressOnLoad;
        for (auto symbol : _symbols)
        {
            symbol->computeFinalAddresses(address);
            address += symbol->getSize();
        }
    }

private:
    AddressSpace _addressSpace;
    uint64_t _baseAddressOnLoad;
    uint64_t _size;

    std::vector<Symbol*> _symbols;
};

/// A section represents a sequence of bytes
/// that will end up in the assembled file.
///
class Section
{
public:
    Section(
        size_t sizeGranularity)
        : _sizeGranularity(sizeGranularity)
    {
    }

    size_t getSize()
    {
        size_t size = 0;
        for (auto segment : _segments)
            size += segment->getSize();

        auto paddedSize = _getPaddedSize(size);
        return paddedSize;
    }

    Segment* addSegment(
        AddressSpace addressSpace,
        uint16_t baseAddressOnLoad,
        uint16_t size)
    {
        Segment* segment = new Segment(addressSpace, baseAddressOnLoad, size);
        addSegment(segment);
        return segment;
    }

    void addSegment(Segment* segment)
    {
        _segments.push_back(segment);
    }

    void writeTo(FILE* stream)
    {
        size_t size = 0;
        for (auto segment : _segments)
        {
            segment->writeTo(stream);
            size += segment->getSize();
        }

        auto paddedSize = _getPaddedSize(size);
        auto paddingRequired = paddedSize - size;
        for (size_t i = 0; i < paddingRequired; ++i)
            fputc(0, stream);
    }

    void computeFinalAddresses()
    {
        for (auto segment : _segments)
            segment->computeFinalAddresses();
    }

private:
    size_t _getPaddedSize(size_t size)
    {
        auto grainCount = ((size + _sizeGranularity - 1) / _sizeGranularity);
        if (grainCount == 0)
            grainCount = 1;
        auto paddedSize = grainCount * _sizeGranularity;
        return paddedSize;

    }

    size_t _sizeGranularity = 1;
    std::vector<Segment*> _segments;
};

class Builder
{
public:
    Builder()
    {}

    Section* addFileSection(size_t sizeGranularity)
    {
        Section* section = new Section(sizeGranularity);
        addFileSection(section);
        return section;
    }

    void addFileSection(Section* section)
    {
        _fileSections.push_back(section);
    }

    Segment* addRAMSegment(
        AddressSpace addressSpace,
        uint16_t baseAddressOnLoad,
        uint16_t size)
    {
        Segment* segment = new Segment(addressSpace, baseAddressOnLoad, size);
        addRAMSegment(segment);
        return segment;
    }

    void addRAMSegment(Segment* segment)
    {
        _ramSegments.push_back(segment);
    }

    void computeFinalAddresses()
    {
        for (auto section : _fileSections)
            section->computeFinalAddresses();
        for (auto segment : _ramSegments)
            segment->computeFinalAddresses();
    }

    void writeTo(FILE* stream)
    {
        for (auto section : _fileSections)
        {
            section->writeTo(stream);
        }
    }

private:
    std::vector<Section*> _fileSections;
    std::vector<Segment*> _ramSegments;
};

Builder gBuilder;

Segment* zeroPageRAM = nullptr;
Segment* stackRAM = nullptr;
Segment* mainRAM = nullptr;
Segment* mainProgramROM = nullptr;
struct {
    Segment* nmi = nullptr;
    Segment* reset = nullptr;
    Segment* irq = nullptr;
} interruptVector;
Segment* chrROMBank0A = nullptr;
Segment* chrROMBank0B = nullptr;

//std::vector<Segment*> gAllSegments;

Section* gHeaderSection = nullptr;
Section* gPRGSection = nullptr;
Section* gCHRSection = nullptr;

//std::vector<Section*> gSections;

void createBasicSectionsAndSegments()
{
    // We start by creating the logical sections that
    // will appear in the binary file that gets written
    // to disk.
    //
    // The order in which we add the file sections matters,
    // because they will be laid out in the output `.nes`
    // file in the order given here.
    //
    // We set the "size granularity" of each section appropriately
    // so that they will be padded out as needed, if they somehow
    // end up being under-full. The required granularities for
    // PRG and CHR are dictated by the `.nes` file format.
    //
    gHeaderSection = gBuilder.addFileSection(1);
    gPRGSection = gBuilder.addFileSection(16*1024);
    gCHRSection = gBuilder.addFileSection(8*1024);

    //
    // Once sections have been created, we start creating
    // the segments, which are related to particular ranges
    // in some address space.
    //

    // Segment that are related to RAM do not get stored in
    // the `.nes` file (there is no built-in mechanism for
    // pre-populating parts of RAM with data from the file).
    // These segments thus don't belong to any of our sections
    // above.
    //
    // The NES had 2KB of internal RAM that is mapped to the
    // address range from 0x0000 to 0x7FF (and is then mirrored
    // over and over up through 0x1FFF).
    //
    // While the internal RAM is contiguous, we will represent
    // it as a few distinct segments, because some ranges have
    // very specific purposes.
    //
    // The "zero page" RAM from 0x0000 to 0x00FF is special
    // because it can be addressed more efficiently than other
    // ranges. It is commonly used for scratch memory (to
    // supplement the very small number of CPU registers), and
    // for any performance-critical global state for the application.
    //
    zeroPageRAM = gBuilder.addRAMSegment(AddressSpace::CPU, 0x0000, 0x100);
    //
    // The address range from 0x0100 to 0x01FF is special because
    // it holds the run-time stack. The 8-bit stack pointer register
    // always points into this range, and things like interrupts
    // may push things onto the stack at unpredictable times. An
    // application shouldn't store additional state in here unless
    // it really knows what it is doing.
    //
    stackRAM = gBuilder.addRAMSegment(AddressSpace::CPU, 0x0100, 0x100);
    //
    // The remaining RAM is not given any special meaning by the
    // hardware, although software titles will often assign special
    // meanings to particular 256-byte-aligned pages.
    //
    mainRAM = gBuilder.addRAMSegment(AddressSpace::CPU, 0x0200, 0x600);

    //
    // Segments that belong in the PRG or CHR ROM are added
    // to the appropriate section created above.
    //
    // The order in which things are added here will affect how
    // these segments get laid out in the file, so eventually
    // I'll need more control so that there's some concept of
    // banks going on...
    //
    // The address space from 0x4020 on is mapped in a way that
    // depends on the cart and its mapper hardware, but a common
    // configuration is to use 0x6000 to 0x7FFF for cart-supplied
    // RAM, and 0x8000 to 0xFFFF for cart ROM (and any mapper
    // registers).
    //
    // The last six bytes of the CPU address space (0xFFFA-0xFFFF)
    // are used for the interrupt vector. These need to appear
    // at the expected offset in any bank that might be mapped
    // into an overlapping range.
    //
    mainProgramROM = gPRGSection->addSegment(AddressSpace::CPU, 0x8000, 0x7FFA);
    interruptVector.nmi = gPRGSection->addSegment(AddressSpace::CPU, 0x7FFA, 2);
    interruptVector.reset = gPRGSection->addSegment(AddressSpace::CPU, 0x7FFC, 2);
    interruptVector.irq = gPRGSection->addSegment(AddressSpace::CPU, 0x7FFE, 2);

    //
    // For a simple NROM setup the CHR ROM can be seen as two banks,
    // each of 4K, corresponding to the "left" and "right" tilesets.
    //

    chrROMBank0A = gCHRSection->addSegment(AddressSpace::PPU, 0x0000, 0x1000);
    chrROMBank0B = gCHRSection->addSegment(AddressSpace::PPU, 0x1000, 0x1000);
}

void emitWaitUntilEndOfFrame(Function* f)
{
    auto label = f->emitLabel();
    f->emitBIT(PPU_STATUS);
    f->emitBPL(label);
}

void createInterruptHandlers()
{
    // We define a trivial interrupt handler that just
    // does an RTI, which can then be used as our
    // temporary handler for NMI and IRQ.
    //
    auto trivialHandler = new Function();
    mainProgramROM->addSymbol(trivialHandler);

    trivialHandler->emitRTI();

    // The handler for reset can't be trivial, because
    // it is what will be called on startup (and when
    // a reset is triggered, and thus acts as kind of
    // our `main()` function.
    //
    auto resetHandler = new Function();
    mainProgramROM->addSymbol(resetHandler);

    //
    // The reset handler needs to take responsibility
    // for getting the hardware into a known state
    // before ordinary "business as usual" program
    // execution starts.
    //

    // We start by disabling all (maskable) interrupts.
    resetHandler->emitSEI();

    // We clear the CPU status flag that indicates "decimal mode,"
    // even though that flag isn't relevant to the CPU (because
    // BCD instructions aren't available on the NES CPU).
    //
    resetHandler->emitCLD(); // clear the decimal mode flag (likely unused)

    // We initialize the stack pointer to 0xFF, which means
    // it points at 0x01FF.
    //
    // Note that the stack pointer on the NES points to the
    // next byte address that will be written on a push,
    // rather than the next byte address that will be read
    // on a pop. The stack grows down (pushes decrement
    // the stack pointer), so initializing the stack pointer
    // to 0xFF means that the runtime stack will (by default
    // reside at the end of its page). If an application
    // knows that its worst-case stack depth is bounded, it
    // may be able to use the earlier bytes in the 0x0100
    // page for other state.
    //
    resetHandler->emitLDX(0xFF); // X = 0xFF
    resetHandler->emitTXS(); // SP = X

    // We initialize the main PPU registers to zero
    // to disable rendering, so the user should be
    // seeing a black screen.
    //
    resetHandler->emitINX(); // X++ (sets X to zero)
    resetHandler->emitSTX(PPU_CTRL);
    resetHandler->emitSTX(PPU_MASK);
    resetHandler->emitSTX(PPU_STATUS);

    // We are going to wait for a total of three frames
    // before trying to move on to execution of ordinary
    // user code, to give the PPU time to warm up.
    //
    // The first two waits come here.
    //
    emitWaitUntilEndOfFrame(resetHandler);
    emitWaitUntilEndOfFrame(resetHandler);

    // Next we will initialize the contents of RAM
    // to all zero values, to ensure they are in
    // a predictable state across application runs.
    //
    resetHandler->emitTXA(); // A = X (which is zero)
    auto memoryInitLabel = resetHandler->emitLabel();
    for (int i = 0; i < 8; ++i)
    {
        auto pageBaseAddress = uint16_t(0x100 * i);
        resetHandler->emitSTA(pageBaseAddress + X);
    }
    resetHandler->emitINX();
    resetHandler->emitBNE(memoryInitLabel);

    // Now we wait one more frame to ensure that
    // the PPU is warmed up.
    //
    emitWaitUntilEndOfFrame(resetHandler);

    // At this point the hardware is, in principle,
    // initialized, and to test that this is the
    // case we will emit some code to start an
    // audio tone playing, and then enter an
    // infinite loop (that will only get interrupted
    // by, well... interrupts).
    //

    resetHandler->emitLDA(0x01);
    resetHandler->emitSTA(APU_4015);
    resetHandler->emitLDA(0x08);
    resetHandler->emitSTA(APU_4002);
    resetHandler->emitLDA(0x02);
    resetHandler->emitSTA(APU_4003);
    resetHandler->emitLDA(0xbf);
    resetHandler->emitSTA(APU_4000);

    auto foreverLabel = resetHandler->emitLabel();
    resetHandler->emitJMP(foreverLabel);


    interruptVector.nmi->emitAbsoluteAddress16(trivialHandler);
    interruptVector.reset->emitAbsoluteAddress16(resetHandler);
    interruptVector.irq->emitAbsoluteAddress16(trivialHandler);
}

void computeFinalAddresses()
{
    gBuilder.computeFinalAddresses();
}

void createHeaderSection()
{
    using namespace INESFileFormat;

    auto mapperID = MapperID::NROM;
    auto nametableArrangement = NametableArrangement::Horizontal;

    size_t prgROMSize = gPRGSection->getSize();
    size_t chrROMSize = gCHRSection->getSize();

    auto prgChunkCount = (prgROMSize + kPRGChunkSize - 1) / kPRGChunkSize;
    auto chrChunkCount = (chrROMSize + kCHRChunkSize - 1) / kCHRChunkSize;

    INESFileFormat::Header fileHeader;
    memset(&fileHeader, 0, sizeof(fileHeader));

    fileHeader.magic[0] = 0x4e;
    fileHeader.magic[1] = 0x45;
    fileHeader.magic[2] = 0x53;
    fileHeader.magic[3] = 0x1a;
    fileHeader.prgROMChunkCount = uint8_t(prgChunkCount);
    fileHeader.chrROMChunkCount = uint8_t(chrChunkCount);
    fileHeader.flags[0] = ((uint32_t(mapperID) & 0x0f) << 4) | (uint32_t(nametableArrangement) & 1);
    fileHeader.flags[1] = (uint32_t(mapperID) & 0xf0);

    auto segment = new Segment(AddressSpace::File, 0, 16);
    segment->addData(fileHeader);

    gHeaderSection->addSegment(segment);
}

void writeOutputFile()
{
    FILE* fileStream = fopen("output.nes", "wb");
    gBuilder.writeTo(fileStream);
    fclose(fileStream);
}


int main(int argc, char** argv)
{
    createBasicSectionsAndSegments();


    // TODO: next we need to create a simple interrupt handling
    // function and then store its address into the interrupt
    // table.
    createInterruptHandlers();

    createHeaderSection();

    computeFinalAddresses();

    writeOutputFile();

    return 0;
}
