// Copyright 2025 Theresa Foley. All rights reserved.

//
// This file implements the top-level entry point for
// the "assembler" application.
//

#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

namespace INESFileFormat
{
    static const size_t kPRGChunkSize = 16 * 1024;
    static const size_t kCHRChunkSize = 8 * 1024;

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
class Block;

struct Address
{
public:
    Address()
    {
    }

    Address(uint64_t offset)
        : _offset(offset)
    {
    }

    Address(Block* block, uint64_t offset = 0)
        : _block(block)
        , _offset(offset)
    {
    }

    Address(Symbol* symbol);

    Block* getBlock() const { return _block; }
    uint64_t getOffset() const { return _offset; }

    uint64_t getFinalValue() const;

private:
    Block* _block = nullptr;
    uint64_t _offset = 0;
};

Address operator+(Address left, int64_t right)
{
    return Address(left.getBlock(), left.getOffset() + right);
}

Address operator-(Address left, int64_t right)
{
    return Address(left.getBlock(), left.getOffset() - right);
}

struct ZeroPageAddress
{
public:
    ZeroPageAddress()
    {
    }

    explicit ZeroPageAddress(Address const& address)
        : _baseAddress(address)
    {
    }

    explicit ZeroPageAddress(uint64_t offset)
        : _baseAddress(offset)
    {
    }

    explicit ZeroPageAddress(Block* block, uint64_t offset = 0)
        : _baseAddress(block, offset)
    {
    }

    explicit ZeroPageAddress(Symbol* symbol)
        : _baseAddress(symbol)
    {
    }

    Address getBaseAddress() const { return _baseAddress; }

private:
    Address _baseAddress;
};

ZeroPageAddress operator+(ZeroPageAddress left, int64_t right)
{
    return ZeroPageAddress(left.getBaseAddress() + right);
}

ZeroPageAddress operator-(ZeroPageAddress left, int64_t right)
{
    return ZeroPageAddress(left.getBaseAddress() - right);
}

template<typename A>
struct MemoryAt
{
public:
    MemoryAt(A const& address)
        : _address(address)
    {
    }

    A getBaseAddress() const { return _address; }

private:
    A _address;
};

template<typename A, typename R>
struct MemoryAtAddressPlusRegister
{
public:
    MemoryAtAddressPlusRegister(A const& baseAddress)
        : _baseAddress(baseAddress)
    {
    }

    A getBaseAddress() const { return _baseAddress; }

private:
    A _baseAddress;
};

enum class XRegisterTag { X };
static const auto X = XRegisterTag::X;

enum class YRegisterTag { Y };
static const auto Y = YRegisterTag::Y;

template<typename A, typename R>
MemoryAtAddressPlusRegister<A, R> operator+(MemoryAt<A> left, R)
{
    return MemoryAtAddressPlusRegister<A, R>(left.getBaseAddress());
}

struct LowByteOf
{
public:
    LowByteOf(Address const& address)
        : _address(address)
    {
    }

    Address getBaseAddress() const { return _address; }

private:
    Address _address;
};

struct HighByteOf
{
public:
    HighByteOf(Address const& address)
        : _address(address)
    {
    }

    Address getBaseAddress() const { return _address; }

private:
    Address _address;
};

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

    void emitAbsoluteAddress16(Address const& address)
    {
        auto offsetInDataToWrite = getSize();
        addData(nullptr, sizeof(uint16_t));

        Fixup fixup;
        fixup.type = Fixup::Type::Absolute16;
        fixup.offsetInDataToWrite = offsetInDataToWrite;
        fixup.targetAddress = address;
        _fixups.push_back(fixup);
    }

    void emitRelativeAddress8(Address const& address)
    {
        auto offsetInDataToWrite = getSize();
        addData(nullptr, sizeof(uint8_t));

        Fixup fixup;
        fixup.type = Fixup::Type::Relative8;
        fixup.offsetInDataToWrite = offsetInDataToWrite;
        fixup.targetAddress = address;
        _fixups.push_back(fixup);
    }

    void emitAbsoluteZeroPageAddress8(ZeroPageAddress const& address)
    {
        auto offsetInDataToWrite = getSize();
        addData(nullptr, sizeof(uint8_t));

        Fixup fixup;
        fixup.type = Fixup::Type::AbsoluteZeroPage8;
        fixup.offsetInDataToWrite = offsetInDataToWrite;
        fixup.targetAddress = address.getBaseAddress();
        _fixups.push_back(fixup);
    }


    void emitImmediateValue8(LowByteOf const& value)
    {
        auto offsetInDataToWrite = getSize();
        addData(nullptr, sizeof(uint8_t));

        Fixup fixup;
        fixup.type = Fixup::Type::AbsoluteLowByte8;
        fixup.offsetInDataToWrite = offsetInDataToWrite;
        fixup.targetAddress = value.getBaseAddress();
        _fixups.push_back(fixup);
    }

    void emitImmediateValue8(HighByteOf const& value)
    {
        auto offsetInDataToWrite = getSize();
        addData(nullptr, sizeof(uint8_t));

        Fixup fixup;
        fixup.type = Fixup::Type::AbsoluteHighByte8;
        fixup.offsetInDataToWrite = offsetInDataToWrite;
        fixup.targetAddress = value.getBaseAddress();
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
            AbsoluteZeroPage8,
            AbsoluteLowByte8,
            AbsoluteHighByte8,
            Relative8,
        };

        Type type;
        uint64_t offsetInDataToWrite;
        Address targetAddress;
    };

    std::vector<Fixup> _fixups;
    uint64_t _address = ~uint64_t(0);

    void _applyFixups();
    void _applyFixup(Fixup const& fixup);
};

class Symbol
{
public:
    Symbol(std::string const& name)
        : _name(name)
    {
    }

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


    template<typename T>
    void addData(T const& value)
    {
        addData(&value, sizeof(value));
    }

    void emitUInt8(uint8_t value)
    {
        addData(&value, sizeof(value));
    }

    void emitUInt16(uint64_t value)
    {
        assert(uint16_t(value) == value);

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


    void emitAbsoluteAddress16(Address const& address)
    {
        getLastBlock()->emitAbsoluteAddress16(address);
    }

    void emitRelativeAddress8(Address const& address)
    {
        getLastBlock()->emitRelativeAddress8(address);
    }

    void emitAbsoluteZeroPageAddress8(ZeroPageAddress const& value)
    {
        getLastBlock()->emitAbsoluteZeroPageAddress8(value);
    }

    void emitImmediateValue8(LowByteOf const& value)
    {
        getLastBlock()->emitImmediateValue8(value);
    }

    void emitImmediateValue8(HighByteOf const& value)
    {
        getLastBlock()->emitImmediateValue8(value);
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
    std::string _name;
    std::vector<Block*> _blocks;
    uint64_t _address = ~uint64_t(0);
};

Address::Address(Symbol* symbol)
    : Address(symbol->getFirstBlock())
{ }

uint64_t Address::getFinalValue() const
{
    uint64_t value = 0;
    if (_block)
        value += _block->getAddress();
    value += _offset;
    return value;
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

    uint64_t targetAbsoluteAddress = fixup.targetAddress.getFinalValue();

    switch (fixup.type)
    {
    default:
        throw 99;

    case Fixup::Type::AbsoluteLowByte8:
    {
        auto value = uint8_t(targetAbsoluteAddress & 0xFF);
        addressValDataPtr[0] = value;
    }
    break;

    case Fixup::Type::AbsoluteZeroPage8:
    {
        auto value = uint8_t(targetAbsoluteAddress & 0xFF);
        assert(value == targetAbsoluteAddress);
        addressValDataPtr[0] = value;
    }
    break;


    case Fixup::Type::AbsoluteHighByte8:
    {
        auto value = uint8_t((targetAbsoluteAddress >> 8) & 0xFF);
        addressValDataPtr[0] = value;
    }
    break;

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


static const uint8_t PPU_CTRL_NAMETABLE_ADDRESS_MASK = 0x03;
static const uint8_t PPU_CTRL_NAMETABLE_ADDRESS_0x2000 = 0x00;
static const uint8_t PPU_CTRL_NAMETABLE_ADDRESS_0x2400 = 0x01;
static const uint8_t PPU_CTRL_NAMETABLE_ADDRESS_0x2800 = 0x02;
static const uint8_t PPU_CTRL_NAMETABLE_ADDRESS_0x2C00 = 0x03;

static const uint8_t PPU_CONTROL_VRAM_ADDRESS_INCREMENT_MODE = 0x04;
static const uint8_t PPU_CONTROL_VRAM_ADDRESS_INCREMENT_H = 0x00;
static const uint8_t PPU_CONTROL_VRAM_ADDRESS_INCREMENT_V = 0x04;

static const uint8_t PPU_CONTROL_SPRITE_TABLE_ADDRESS_MASK = 0x08;
static const uint8_t PPU_CONTROL_SPRITE_TABLE_ADDRESS_0x0000 = 0x00;
static const uint8_t PPU_CONTROL_SPRITE_TABLE_ADDRESS_0x1000 = 0x08;

static const uint8_t PPU_CONTROL_BACKGROUND_PATTERN_TABLE_ADDRESS_MASK = 0x10;
static const uint8_t PPU_CONTROL_BACKGROUND_PATTERN_TABLE_ADDRESS_0x0000 = 0x00;
static const uint8_t PPU_CONTROL_BACKGROUND_PATTERN_TABLE_ADDRESS_0x1000 = 0x10;

static const uint8_t PPU_CONTROL_SPRITE_SIZE_MODE_MASK = 0x20;
static const uint8_t PPU_CONTROL_SPRITE_SIZE_MODE_8x8 = 0x00;
static const uint8_t PPU_CONTROL_SPRITE_SIZE_MODE_8x16 = 0x20;

static const uint8_t PPU_CONTROL_VBLANK_NMI_MODE_MASK = 0x80;
static const uint8_t PPU_CONTROL_VBLANK_NMI_MODE_DISABLED = 0x00;
static const uint8_t PPU_CONTROL_VBLANK_NMI_MODE_ENABLED = 0x80;

static const uint8_t PPU_MASK_SHOW_BACKGROUND_IN_LEFTMOST_8_PIXELS_MASK = 0x02;
static const uint8_t PPU_MASK_SHOW_BACKGROUND_IN_LEFTMOST_8_PIXELS_DISABLED = 0x00;
static const uint8_t PPU_MASK_SHOW_BACKGROUND_IN_LEFTMOST_8_PIXELS_ENABLED = 0x02;

static const uint8_t PPU_MASK_SHOW_SPRITES_IN_LEFTMOST_8_PIXELS_MASK = 0x04;
static const uint8_t PPU_MASK_SHOW_SPRITES_IN_LEFTMOST_8_PIXELS_DISABLED = 0x00;
static const uint8_t PPU_MASK_SHOW_SPRITES_IN_LEFTMOST_8_PIXELS_ENABLED = 0x04;

static const uint8_t PPU_MASK_BACKGROUND_LAYER_MASK = 0x08;
static const uint8_t PPU_MASK_BACKGROUND_LAYER_DISABLED = 0x00;
static const uint8_t PPU_MASK_BACKGROUND_LAYER_ENABLED = 0x08;

static const uint8_t PPU_MASK_SPRITE_LAYER_MASK = 0x10;
static const uint8_t PPU_MASK_SPRITE_LAYER_DISABLED = 0x00;
static const uint8_t PPU_MASK_SPRITE_LAYER_ENABLED = 0x10;

static const uint8_t PPU_STATUS_SPRITE_OVERFLOW_FLAG = 0x20;
static const uint8_t PPU_STATUS_SPRITE_ZERO_HIT_FLAG = 0x40;
static const uint8_t PPU_STATUS_VBLANK_FLAG = 0x80;

static const auto PPU_CTRL = Address(0x2000);
static const auto PPU_MASK = Address(0x2001);
static const auto PPU_STATUS = Address(0x2002);
static const auto PPU_SCROLL = Address(0x2005);
static const auto PPU_ADDR = Address(0x2006);
static const auto PPU_DATA = Address(0x2007);

static const auto OAM_ADDR = Address(0x2003);
static const auto OAM_DATA = Address(0x2004);
static const auto OAM_DMA = Address(0x4014);

static const auto APU_4000 = Address(0x4000);
static const auto APU_4002 = Address(0x4002);
static const auto APU_4003 = Address(0x4003);
static const auto APU_4015 = Address(0x4015);


template<typename RegisterTag>
struct AddressPlusRegister
{
public:
    explicit AddressPlusRegister(Address baseAddress)
        : _baseAddress(baseAddress)
    {
    }

    Address getBaseAddress() const { return _baseAddress; }

private:
    Address _baseAddress;
};

AddressPlusRegister<XRegisterTag> operator+(Address left, XRegisterTag right)
{
    return AddressPlusRegister<XRegisterTag>(left);
}

AddressPlusRegister<YRegisterTag> operator+(Address left, YRegisterTag right)
{
    return AddressPlusRegister<YRegisterTag>(left);
}

template<typename T>
AddressPlusRegister<T> operator+(AddressPlusRegister<T> left, int64_t right)
{
    return AddressPlusRegister<T>(left.getBaseAddress() + right);
}

template<typename T>
AddressPlusRegister<T> operator-(AddressPlusRegister<T> left, int64_t right)
{
    return AddressPlusRegister<T>(left.getBaseAddress() - right);
}

using AddressPlusX = AddressPlusRegister<XRegisterTag>;
using AddressPlusY = AddressPlusRegister<YRegisterTag>;

class Function : public Symbol
{
public:
    Function(std::string const& name)
        : Symbol(name)
    {
    }

    Block* emitLabel()
    {
        return addBlock();
    }

    void emitOpcode(uint8_t opcode)
    {
        emitUInt8(opcode);
    }

    /*
    void emitAbsoluteAddress16(Address address, int64_t offset = 0)
    {
        uint64_t value = address.getValue() + offset;
        emitUInt16(value);
    }

    void emitAbsoluteAddress16(AddressPlusX operand, int64_t offset = 0)
    {
        emitAbsoluteAddress16(operand.getAddress(), offset);
    }
    */

    void emitRTI()
    {
        emitOpcode(0x40);
    }

    void emitBIT(Address const& address)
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

    void emitLDY(uint8_t value)
    {
        emitOpcode(0xA0);
        emitImmediateValue8(value);
    }

    void emitTXS()
    {
        emitOpcode(0x9A);
    }

    void emitSTA(ZeroPageAddress const& destination)
    {
        emitOpcode(0x85);
        emitAbsoluteZeroPageAddress8(destination);
    }


    void emitSTA(Address const& destination)
    {
        emitOpcode(0x8D);
        emitAbsoluteAddress16(destination);
    }

    void emitSTA(AddressPlusX const& destination)
    {
        emitOpcode(0x9D);
        emitAbsoluteAddress16(destination.getBaseAddress());
    }

    void emitSTX(Address const& address)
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

    void emitLDA(LowByteOf const& value)
    {
        emitOpcode(0xA9);
        emitImmediateValue8(value);
    }

    void emitLDA(HighByteOf const& value)
    {
        emitOpcode(0xA9);
        emitImmediateValue8(value);
    }

    void emitLDA(AddressPlusX const& sourceAddress)
    {
        emitOpcode(0xBD);
        emitAbsoluteAddress16(sourceAddress.getBaseAddress());
    }

    void emitLDA(MemoryAtAddressPlusRegister<ZeroPageAddress, YRegisterTag> const& sourceAddress)
    {
        emitOpcode(0xB1);
        emitAbsoluteZeroPageAddress8(sourceAddress.getBaseAddress());
    }

    void emitINC(ZeroPageAddress address)
    {
        emitOpcode(0xE6);
        emitAbsoluteZeroPageAddress8(address);
    }

    void emitINX()
    {
        emitOpcode(0xE8);
    }

    void emitINY()
    {
        emitOpcode(0xC8);
    }

    void emitDEX()
    {
        emitOpcode(0xCA);
    }

    void emitDEY()
    {
        emitOpcode(0x88);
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
    Segment(
        std::string const& name,
        AddressSpace addressSpace,
        uint64_t baseAddressOnLoad,
        uint64_t size)
        : _name(name)
        , _addressSpace(addressSpace)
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

    Symbol* addSymbol(std::string const& name)
    {
        Symbol* symbol = new Symbol(name);
        addSymbol(symbol);
        return symbol;
    }

    void addData(std::string const& name, void const* data, size_t size)
    {
        auto symbol = addSymbol(name);
        symbol->addData(data, size);
    }

    template<typename T>
    void addData(std::string const& name, T const& value)
    {
        addData(name, &value, sizeof(value));
    }

#if 0
    void emitAbsoluteAddress16(Symbol* target)
    {
        auto symbol = addSymbol();
        symbol->emitAbsoluteAddress16(target);
    }
#endif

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
    std::string _name;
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
        std::string const& name,
        size_t sizeGranularity)
        : _name(name)
        , _sizeGranularity(sizeGranularity)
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
        std::string const& name,
        AddressSpace addressSpace,
        uint16_t baseAddressOnLoad,
        uint16_t size)
    {
        Segment* segment = new Segment(name, addressSpace, baseAddressOnLoad, size);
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

    std::string _name;
    size_t _sizeGranularity = 1;
    std::vector<Segment*> _segments;
};

class Builder
{
public:
    Builder()
    {}

    Section* addFileSection(
        std::string const& name,
        size_t sizeGranularity)
    {
        Section* section = new Section(name, sizeGranularity);
        addFileSection(section);
        return section;
    }

    void addFileSection(Section* section)
    {
        _fileSections.push_back(section);
    }

    Segment* addRAMSegment(
        std::string const& name,
        AddressSpace addressSpace,
        uint16_t baseAddressOnLoad,
        uint16_t size)
    {
        Segment* segment = new Segment(name, addressSpace, baseAddressOnLoad, size);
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
    Segment* segment = nullptr;

    Symbol* nmi = nullptr;
    Symbol* reset = nullptr;
    Symbol* irq = nullptr;
} interruptVector;
Segment* chrROM = nullptr;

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
    gHeaderSection = gBuilder.addFileSection("header", 1);
    gPRGSection = gBuilder.addFileSection("prg", 16*1024);
    gCHRSection = gBuilder.addFileSection("chr", 8*1024);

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
    zeroPageRAM = gBuilder.addRAMSegment("zp", AddressSpace::CPU, 0x0000, 0x100);
    //
    // The address range from 0x0100 to 0x01FF is special because
    // it holds the run-time stack. The 8-bit stack pointer register
    // always points into this range, and things like interrupts
    // may push things onto the stack at unpredictable times. An
    // application shouldn't store additional state in here unless
    // it really knows what it is doing.
    //
    stackRAM = gBuilder.addRAMSegment("stack", AddressSpace::CPU, 0x0100, 0x100);
    //
    // The remaining RAM is not given any special meaning by the
    // hardware, although software titles will often assign special
    // meanings to particular 256-byte-aligned pages.
    //
    mainRAM = gBuilder.addRAMSegment("ram", AddressSpace::CPU, 0x0200, 0x600);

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
    mainProgramROM = gPRGSection->addSegment("prg", AddressSpace::CPU, 0x8000, 0x7FFA);

    interruptVector.segment = gPRGSection->addSegment("interruptVector", AddressSpace::CPU, 0x7FFA, 6);
    interruptVector.nmi = interruptVector.segment->addSymbol("nmi");
    interruptVector.reset = interruptVector.segment->addSymbol("reset");
    interruptVector.irq = interruptVector.segment->addSymbol("irq");

    //
    // For a simple NROM setup the CHR ROM can be seen as two banks,
    // each of 4K, corresponding to the "left" and "right" tilesets.
    //

    chrROM = gCHRSection->addSegment("chr", AddressSpace::PPU, 0x0000, 0x2000);
}

void emitWaitUntilEndOfFrame(Function* f)
{
    auto label = f->emitLabel();
    f->emitBIT(PPU_STATUS);
    f->emitBPL(label);
}

void emitBackgroundInit(Function* f);


void createInterruptHandlers()
{
    // We define a trivial interrupt handler that just
    // does an RTI, which can then be used as our
    // temporary handler for NMI and IRQ.
    //
    auto trivialHandler = new Function("trivialInterruptHandler");
    mainProgramROM->addSymbol(trivialHandler);

    trivialHandler->emitRTI();

    // The handler for reset can't be trivial, because
    // it is what will be called on startup (and when
    // a reset is triggered, and thus acts as kind of
    // our `main()` function.
    //
    auto resetHandler = new Function("resetHandler");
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

    emitBackgroundInit(resetHandler);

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

    auto segment = new Segment("header", AddressSpace::File, 0, 16);
    segment->addData("header", fileHeader);

    gHeaderSection->addSegment(segment);
}

int writeOutputFile()
{
    FILE* fileStream = fopen("output.nes", "wb");
    if (!fileStream)
    {
        perror("Could not open output.nes");
        return EXIT_FAILURE;
    }

    gBuilder.writeTo(fileStream);
    fclose(fileStream);
    return EXIT_SUCCESS;
}

int getPalletteIndexForTile(
    int tableIndex,
    int tileX,
    int tileY,
    int pixelX,
    int pixelY)
{
    uint32_t bits = tileX + 16 * tileY + 256;

    uint32_t bitIndex = 0;

    if (pixelY >= 4)
    {
        bitIndex += 3;
        pixelY = 7 - pixelY;
    }
    if (pixelX >= 4)
    {
        bitIndex += 2;
        pixelX = 7 - pixelX;
    }
    if (tableIndex != 0)
    {
        pixelY = 3 - pixelY;
    }
    if (pixelX > pixelY)
    {
        bitIndex += 1;
    }

    bitIndex = (bitIndex & 0xF) * 2;
    bits >>= bitIndex;
    return bits & 0x3;
}

void fillInPatternTables()
{
    // two pattern tables
    for (int tableIndex = 0; tableIndex < 2; ++tableIndex)
    {
        auto tableSymbol = chrROM->addSymbol("patternTable" + std::to_string(tableIndex));

        // 16 by 16 tiles
        for (int tileY = 0; tileY < 16; ++tileY)
        for (int tileX = 0; tileX < 16; ++tileX)
        {
            // Each tile is 8x8 pixels, stored as 16 bytes.
            // Each pixel is a 2-bit index into some palette,
            // and the bits get split across two "planes"
            // (in the sense of color planes), so the overall
            // ordering is that you have 8 bytes for the
            // plane that holds the least signifiant bit
            // and 8 bytes for the plan that holds the
            // most significant bit.
            //
            for (int plane = 0; plane < 2; ++plane)
            {
                // Within a plane, each row of pixels becomes
                // a single byte.
                //
                for (int pixelY = 0; pixelY < 8; ++pixelY)
                {
                    uint8_t rowData = 0x00;

                    // Each pixel within the row is one bit,
                    // with the least significant bit being
                    // the pixel with lowest X position.
                    //
                    for (int pixelX = 0; pixelX < 8; ++pixelX)
                    {
                        auto paletteIndex = getPalletteIndexForTile(
                            tableIndex,
                            tileX, tileY,
                            pixelX, pixelY);

                        if (paletteIndex & (1 << plane))
                        {
                            rowData |= (1 << pixelX);
                        }
                    }

                    tableSymbol->addData(rowData);
                }

            }
            // 
            //
            // each 8-pixel-wide row is stored in two consecutive bytes
            //
        }
    }
}

Symbol* gNameTable = nullptr;

void createNameTable()
{
    // We are going to create a block of memory that will be a static
    // representation of what we want to store in the PPU name table.
    //
    auto nameTable = mainProgramROM->addSymbol("nameTable");
    gNameTable = nameTable;

    // A name table is 1024 bytes, and comprises:
    //
    // * A grid of 32x30 8-bit indices that tell the PPU what
    //   graphics (from the chosen pattern table) to use for that tile.
    //   These tiles are 8x8 pixels each.
    //   This grid is encoded in the obvious row-major layout
    //   one might assume/expect.
    //
    // * A second grid, the attribute table, determines what pallete
    //   applies to each tile. Tiles are grouped into 4x4 tile (32x32 pixel)
    //   blocks, and the attribute table is 64 bytes with one byte per 4x4 block
    //   (in row-major order). That's enough storage for a 32x32 grid of
    //   tiles, but the tile indices only cover 32x30.
    //
    //   Each 4x4 block is broken down into a grid of 2x2 tile (16x16 pixel)
    //   "megatiles", and a byte in the attribute table uses two bits per
    //   megatile to encode the index of the background pallete to use for
    //   all the tiles in that megatile.
    //
    for (int tileY = 0; tileY < 30; ++tileY)
    {
        for (int tileX = 0; tileX < 32; ++tileX)
        {
            uint8_t tileIndex = uint8_t((tileX + tileY) & 0xFF);
            nameTable->addData(tileIndex);
        }
    }

    for (int blockY = 0; blockY < 8; ++blockY)
    {
        for (int blockX = 0; blockX < 8; ++blockX)
        {
            uint8_t blockData = 0;
            for (int megaTileY = 0; megaTileY < 2; ++megaTileY)
            {
                for (int megaTileX = 0; megaTileX < 2; ++megaTileX)
                {
                    int fullMegaTileX = blockX * 2 + megaTileX;
                    int fullMegaTileY = blockY * 2 + megaTileY;

                    uint8_t paletteIndex = uint8_t((fullMegaTileX + fullMegaTileY) % 4);

                    blockData = (blockData << 2) | paletteIndex;
                }
            }
            nameTable->addData(blockData);
        }
    }
}

void emitPaletteInit(Function* f)
{
    // The palettes are stored in PPU RAM at 0x3F00-0x3F1F.
    //
    // Each palette is 4 one-byte entries, and each entry
    // is an index into the table of 64 colors that the
    // PPU provides (only a subset of which are usable
    // and interesting...).
    //
    // There are four palettes for backgrounds, and
    // four for sprites.
    //
    static const int kPaletteBytes = 32;

    // Let's create a symbol that will represent the pallettes
    // we want to initialize to.
    //
    uint8_t initialPalette[kPaletteBytes] =
    {
        0x0F, 0x00, 0x10, 0x20,
        0x06, 0x16, 0x26, 0x36,
        0x0A, 0x1A, 0x2A, 0x3A,
        0x01, 0x11, 0x21, 0x31,

        0x0F, 0x00, 0x10, 0x20,
        0x06, 0x16, 0x26, 0x36,
        0x0A, 0x1A, 0x2A, 0x3A,
        0x01, 0x11, 0x21, 0x31,
    };
    //
    // The loop below is going to traverse through our
    // memory symbol *backwards*, so we'll actually write
    // the data out in the opposite order from how it
    // appears in the array there.
    //
    auto paletteData = mainProgramROM->addSymbol("paletteData");
    for (int i = 0; i < kPaletteBytes; ++i)
    {
        uint8_t data = initialPalette[(kPaletteBytes-1) - i];
        paletteData->addData(data);
    }

    // Writes to the palettes are similar to any other
    // writes to PPU memory from the CPU: we need to
    // use two writes to `PPU_ADDR` to set 16-bit address
    // we want to write to, and then a sequence of
    // writes to `PPU_DATA` to actually output data.
    // Each write to `PPU_DATA` causes an auto-increment,
    // where the amount to increment by is given by
    // the settings in `PPU_CTRL`.
    //

    //
    // TODO: ensure state is consistent by reading `PPU_STATUS`,
    // and then also writing to `PPU_CTRL` to ensure that the
    // increment mode is set to 1-byte-per-write.
    //

    // Write to `PPU_ADDR` to set the initial destination
    // address to 0x3F00.
    //
    f->emitLDA(0x3F);
    f->emitSTA(PPU_ADDR);
    f->emitLDA(0x00);
    f->emitSTA(PPU_ADDR);

    f->emitLDX((uint8_t)kPaletteBytes);

    auto loop = f->emitLabel();
    f->emitLDA(Address(paletteData) + X - 1);
    f->emitSTA(PPU_DATA);
    f->emitDEX();
    f->emitBNE(loop);
}

void emitBackgroundInit(Function* f)
{
    auto nameTable = gNameTable;

    // We basically want to write all 1024 bytes
    // from `nameTable` to the PPU name table memory
    // we plan to use.
    //
    // For simplicity, we'll use the name table at PPU address
    // 0x2000.
    //
    // Before anybody is likely to see the background,
    // though, we'll need to set up the background palettes.
    //
    emitPaletteInit(f);

    //
    // The setup to write the name table and attribute
    // table memory should be comparable to what we did
    // for the palette...
    //
    // The big differences here are that (1) we have more
    // than 256 bytes to copy, and (2) we stored the data
    // in the order it is expected, rather than in reverse
    // order...
    //
    // First things first, we'll treat this as a nested
    // loop using both X and Y, where we do 4 iterations
    // of X and 256 of Y, to get a total of 1024 iterations.
    //


    // Begin writing to PPU nametable 0 (which is followed
    // by attribute table 0).
    //
    f->emitLDA(0x20);
    f->emitSTA(PPU_ADDR);
    f->emitLDA(0x00);
    f->emitSTA(PPU_ADDR);

    {
        auto tmpPtr = ZeroPageAddress( zeroPageRAM->addSymbol("tmpPtr") );
        f->emitLDA(LowByteOf(nameTable));
        f->emitSTA(tmpPtr);
        f->emitLDA(HighByteOf(nameTable));
        f->emitSTA(tmpPtr + 1);


        f->emitLDX(4);
        auto outerLoop = f->emitLabel();

        {
            f->emitLDY(0);
            auto innerLoop = f->emitLabel();

            f->emitLDA(MemoryAt(tmpPtr) + Y);
            f->emitSTA(PPU_DATA);

            f->emitINY();
            f->emitBNE(innerLoop);
        }

        // After we've read 256 values from the `tmpPtr`,
        // we need to increment it to the next 256-byte
        // page.
        //
        f->emitINC(tmpPtr + 1);

        f->emitDEX();
        f->emitBNE(outerLoop);
    }


    f->emitLDA(PPU_MASK_BACKGROUND_LAYER_ENABLED);
    f->emitSTA(PPU_MASK);

    f->emitLDA(0x80);
    f->emitSTA(PPU_CTRL);

    //
    // TODO: once we've initialized that memory, we should
    // in theory be able to toggle the PPU status so that
    // it starts displaying that stuff...
    //



}

int main(int argc, char** argv)
{
    createBasicSectionsAndSegments();

    createNameTable();

    createInterruptHandlers();

    fillInPatternTables();

    createHeaderSection();

    computeFinalAddresses();

    return writeOutputFile();
}
