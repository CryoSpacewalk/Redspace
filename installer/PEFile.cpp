/*******************************************************************************
********************************   Team AT4RE   ********************************
********************************************************************************
*******************  PLEASE DON'T CHANGE/REMOVE THIS HEADER  *******************
********************************************************************************
**                                                                            **
**  Title:      PEFile class.                                                 **
**  Desc:       A handy class to manipulate pe files.                         **
**  Author:     MohammadHi [ in4matics at hotmail dot com ]                   **
**  WwW:        AT4RE      [ http://www.at4re.com ]                           **
**  Date:       2008-01-28                                                    **
**                                                                            **
********************************************************************************
*******************************************************************************/

#include "PEFile.h"

#include <cstring>
#include <string>

//==============================================================================
PEFile::PEFile() {
    init();
}
//==============================================================================
PEFile::PEFile(const wchar_t* filePath) {
    init();
    loadFromFile(filePath);
}
//==============================================================================
PEFile::~PEFile() {
    unloadFile();
}
//==============================================================================
void PEFile::init() {
    ZeroMemory(&dosHeader, sizeof(dosHeader));
    ZeroMemory(&dosStub, sizeof(dosStub));
    ZeroMemory(&peHeaders, sizeof(peHeaders));
    ZeroMemory(sectionTable, sizeof(sectionTable));
    ZeroMemory(&reservedData, sizeof(reservedData));
    ZeroMemory(sections, sizeof(sections));
    ZeroMemory(&importTable, sizeof(importTable));
    ZeroMemory(&newImports, sizeof(newImports));
    ZeroMemory(ownsSectionData, sizeof(ownsSectionData));
    peMemory = nullptr;
    peFileSize = 0;
    loaded = false;
    errorMsg.clear();
}
//==============================================================================
void PEFile::freeImportList(PE_IMPORT_DLL& head) {
    PE_IMPORT_DLL* dll = &head;
    bool isHead = true;
    while (dll != nullptr) {
        PE_IMPORT_FUNCTION* fn = dll->Functions;
        while (fn != nullptr) {
            PE_IMPORT_FUNCTION* nextFn = fn->Next;
            delete fn;
            fn = nextFn;
        }
        PE_IMPORT_DLL* nextDll = dll->Next;
        if (!isHead) {
            delete dll;
        }
        isHead = false;
        dll = nextDll;
    }
    ZeroMemory(&head, sizeof(head));
}
//==============================================================================
bool PEFile::readFileData(const wchar_t* filePath) {
    HANDLE fileHandle = CreateFileW(filePath, GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fileHandle == INVALID_HANDLE_VALUE) {
        errorMsg = "Could not open file (Win32 error " + std::to_string(GetLastError()) + ").";
        return false;
    }

    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(fileHandle, &sizeLi) || sizeLi.QuadPart < static_cast<LONGLONG>(sizeof(PE_DOS_HEADER)) ||
        sizeLi.QuadPart > 0x7FFFFFFFLL) {
        CloseHandle(fileHandle);
        errorMsg = "Invalid or empty file size.";
        return false;
    }
    peFileSize = static_cast<DWORD>(sizeLi.QuadPart);

    peMemory = static_cast<char*>(VirtualAlloc(nullptr, peFileSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (peMemory == nullptr) {
        CloseHandle(fileHandle);
        errorMsg = "Could not allocate memory to read PE file.";
        return false;
    }

    DWORD bytesRead = 0;
    if (!ReadFile(fileHandle, peMemory, peFileSize, &bytesRead, nullptr) || bytesRead != peFileSize) {
        CloseHandle(fileHandle);
        errorMsg = "Could not read PE file (Win32 error " + std::to_string(GetLastError()) + ").";
        return false;
    }

    CloseHandle(fileHandle);
    return true;
}
//==============================================================================
bool PEFile::checkValidity() {
    if (dosHeader.Signature != IMAGE_DOS_SIGNATURE || peHeaders.Signature != IMAGE_NT_SIGNATURE) {
        errorMsg = "Not a valid PE file.";
        unloadFile();
        return false;
    }

    if (peHeaders.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        errorMsg = "Target executable is not a 32-bit (PE32) binary.";
        unloadFile();
        return false;
    }

    if (peHeaders.FileHeader.NumberOfSections == 0 || peHeaders.FileHeader.NumberOfSections > MAX_SECTION_COUNT) {
        errorMsg = "Unsupported section count in PE file.";
        unloadFile();
        return false;
    }

    return true;
}
//==============================================================================
bool PEFile::readHeaders() {
    CopyMemory(&dosHeader, peMemory, sizeof(PE_DOS_HEADER));

    if (dosHeader.PEHeaderOffset < static_cast<LONG>(sizeof(PE_DOS_HEADER)) ||
        static_cast<DWORD>(dosHeader.PEHeaderOffset) + sizeof(PE_NT_HEADERS) > peFileSize) {
        errorMsg = "Corrupt PE header offset.";
        unloadFile();
        return false;
    }

    dosStub.RawData = peMemory + sizeof(PE_DOS_HEADER);
    dosStub.Size = static_cast<DWORD>(dosHeader.PEHeaderOffset) - static_cast<DWORD>(sizeof(PE_DOS_HEADER));
    CopyMemory(&peHeaders, peMemory + dosHeader.PEHeaderOffset, sizeof(PE_NT_HEADERS));

    if (!checkValidity()) {
        return false;
    }

    const DWORD sectionTableOffset = static_cast<DWORD>(dosHeader.PEHeaderOffset) +
                                     static_cast<DWORD>(sizeof(PE_NT_HEADERS));
    const DWORD sectionTableSize = static_cast<DWORD>(peHeaders.FileHeader.NumberOfSections) *
                                   static_cast<DWORD>(sizeof(PE_SECTION_HEADER));
    if (sectionTableOffset + sectionTableSize > peFileSize) {
        errorMsg = "PE section table extends past end of file.";
        unloadFile();
        return false;
    }

    ZeroMemory(sectionTable, sizeof(sectionTable));
    CopyMemory(sectionTable, peMemory + sectionTableOffset, sectionTableSize);

    return true;
}
//==============================================================================
bool PEFile::readBody() {
    const DWORD reservedDataOffset = static_cast<DWORD>(dosHeader.PEHeaderOffset) +
                                     static_cast<DWORD>(sizeof(PE_NT_HEADERS)) +
                                     static_cast<DWORD>(peHeaders.FileHeader.NumberOfSections) *
                                         static_cast<DWORD>(sizeof(PE_SECTION_HEADER));

    const DWORD firstSectionBound = sectionTable[0].PointerToRawData > 0
                                        ? sectionTable[0].PointerToRawData
                                        : sectionTable[0].VirtualAddress;

    reservedData.Offset = reservedDataOffset;
    reservedData.RawData = peMemory + reservedDataOffset;
    reservedData.Size = firstSectionBound > reservedDataOffset ? (firstSectionBound - reservedDataOffset) : 0;

    for (WORD i = 0; i < peHeaders.FileHeader.NumberOfSections; ++i) {
        if (sectionTable[i].PointerToRawData > peFileSize ||
            sectionTable[i].SizeOfRawData > peFileSize - sectionTable[i].PointerToRawData) {
            errorMsg = "PE section data extends past end of file.";
            unloadFile();
            return false;
        }
        sections[i].Offset = sectionTable[i].PointerToRawData;
        sections[i].RawData = peMemory + sectionTable[i].PointerToRawData;
        sections[i].Size = sectionTable[i].SizeOfRawData;
    }

    return true;
}
//==============================================================================
bool PEFile::readImportTable() {
    const DWORD tableRVA = peHeaders.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    const DWORD tableOffset = rvaToOffset(tableRVA);
    if (tableOffset == 0 || tableOffset + sizeof(IMAGE_IMPORT_DESCRIPTOR) > peFileSize) {
        errorMsg = "Could not locate PE import table.";
        return false;
    }

    freeImportList(importTable);

    auto* importDesc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(peMemory + tableOffset);
    PE_IMPORT_DLL* importDll = &this->importTable;

    while (importDesc->Name != 0) {
        const DWORD nameOff = rvaToOffset(importDesc->Name);
        if (nameOff == 0 || nameOff >= peFileSize) {
            break;
        }
        importDll->DllName = peMemory + nameOff;

        const DWORD thunkRva = importDesc->OriginalFirstThunk > 0
                                   ? importDesc->OriginalFirstThunk
                                   : importDesc->FirstThunk;
        const DWORD thunkOff = rvaToOffset(thunkRva);
        if (thunkOff != 0 && thunkOff + sizeof(IMAGE_THUNK_DATA32) <= peFileSize) {
            auto* importThunk = reinterpret_cast<IMAGE_THUNK_DATA32*>(peMemory + thunkOff);
            if (importThunk->u1.AddressOfData != 0) {
                importDll->Functions = new PE_IMPORT_FUNCTION();
                ZeroMemory(importDll->Functions, sizeof(PE_IMPORT_FUNCTION));
                PE_IMPORT_FUNCTION* importFunction = importDll->Functions;

                while (true) {
                    if ((importThunk->u1.Ordinal & IMAGE_ORDINAL_FLAG32) == IMAGE_ORDINAL_FLAG32) {
                        importFunction->FunctionId = static_cast<int>(IMAGE_ORDINAL32(importThunk->u1.Ordinal));
                    } else {
                        const DWORD nameOffset = rvaToOffset(importThunk->u1.AddressOfData);
                        if (nameOffset != 0 && nameOffset + 2 < peFileSize) {
                            importFunction->FunctionName = peMemory + nameOffset + 2;
                        }
                    }

                    ++importThunk;
                    if (reinterpret_cast<char*>(importThunk + 1) > peMemory + peFileSize ||
                        importThunk->u1.AddressOfData == 0) {
                        break;
                    }
                    importFunction->Next = new PE_IMPORT_FUNCTION();
                    ZeroMemory(importFunction->Next, sizeof(PE_IMPORT_FUNCTION));
                    importFunction = importFunction->Next;
                }
            }
        }

        ++importDesc;
        if (reinterpret_cast<char*>(importDesc + 1) > peMemory + peFileSize || importDesc->Name == 0) {
            break;
        }
        importDll->Next = new PE_IMPORT_DLL();
        ZeroMemory(importDll->Next, sizeof(PE_IMPORT_DLL));
        importDll = importDll->Next;
    }

    return true;
}
//==============================================================================
bool PEFile::loadFromFile(const wchar_t* filePath) {
    unloadFile();
    errorMsg.clear();

    loaded = readFileData(filePath) &&
             readHeaders() &&
             readBody() &&
             readImportTable();
    if (!loaded) {
        unloadFile();
    }
    return loaded;
}
//==============================================================================
bool PEFile::hasImport(const char* dllName) const {
    if (!loaded || !dllName) {
        return false;
    }
    const PE_IMPORT_DLL* dll = &this->importTable;
    while (dll != nullptr) {
        if (dll->DllName != nullptr && _stricmp(dll->DllName, dllName) == 0) {
            return true;
        }
        dll = dll->Next;
    }
    return false;
}
//==============================================================================
bool PEFile::hasSection(const char* name) const {
    if (!loaded || !name) {
        return false;
    }
    for (WORD i = 0; i < peHeaders.FileHeader.NumberOfSections; ++i) {
        char secName[9]{};
        CopyMemory(secName, sectionTable[i].Name, 8);
        if (_stricmp(secName, name) == 0) {
            return true;
        }
    }
    return false;
}
//==============================================================================
bool PEFile::writeAll(HANDLE fileHandle, const void* data, DWORD size) {
    if (size == 0) {
        return true;
    }
    DWORD bytesWritten = 0;
    return WriteFile(fileHandle, data, size, &bytesWritten, nullptr) != FALSE && bytesWritten == size;
}
//==============================================================================
bool PEFile::saveToFile(const wchar_t* filePath) {
    if (!loaded) {
        errorMsg = "No PE file loaded.";
        return false;
    }

    commit();
    if (newImports.DllName != nullptr) {
        buildImportTable();
    }

    const std::wstring tmpPath = std::wstring(filePath) + L".tmp";
    HANDLE fileHandle = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fileHandle == INVALID_HANDLE_VALUE) {
        errorMsg = "Could not create output file (Win32 error " + std::to_string(GetLastError()) + ").";
        return false;
    }

    bool ok = true;
    ok = ok && writeAll(fileHandle, &dosHeader, sizeof(PE_DOS_HEADER));
    ok = ok && writeAll(fileHandle, dosStub.RawData, dosStub.Size);

    const DWORD afterStub = static_cast<DWORD>(sizeof(PE_DOS_HEADER)) + dosStub.Size;
    if (static_cast<DWORD>(dosHeader.PEHeaderOffset) > afterStub) {
        ok = ok && writePadding(fileHandle, static_cast<DWORD>(dosHeader.PEHeaderOffset) - afterStub);
    }

    ok = ok && writeAll(fileHandle, &peHeaders, sizeof(PE_NT_HEADERS));
    ok = ok && writeAll(fileHandle, sectionTable,
                        static_cast<DWORD>(peHeaders.FileHeader.NumberOfSections) * sizeof(PE_SECTION_HEADER));
    ok = ok && writeAll(fileHandle, reservedData.RawData, reservedData.Size);

    for (WORD i = 0; ok && i < peHeaders.FileHeader.NumberOfSections; ++i) {
        const DWORD currentPos = SetFilePointer(fileHandle, 0, nullptr, FILE_CURRENT);
        if (currentPos == INVALID_SET_FILE_POINTER) {
            ok = false;
            break;
        }
        if (sectionTable[i].PointerToRawData > currentPos) {
            ok = ok && writePadding(fileHandle, sectionTable[i].PointerToRawData - currentPos);
        }
        ok = ok && writeAll(fileHandle, sections[i].RawData, sections[i].Size);
    }

    CloseHandle(fileHandle);

    if (!ok) {
        errorMsg = "Failed while writing patched PE data (Win32 error " + std::to_string(GetLastError()) + ").";
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    if (!MoveFileExW(tmpPath.c_str(), filePath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        errorMsg = "Could not replace target file (Win32 error " + std::to_string(GetLastError()) + ").";
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    return true;
}
//==============================================================================
bool PEFile::writePadding(HANDLE fileHandle, DWORD paddingSize) {
    if (paddingSize == 0) {
        return true;
    }

    char* padding = new char[paddingSize]();
    const bool ok = writeAll(fileHandle, padding, paddingSize);
    delete[] padding;
    return ok;
}
//==============================================================================
void PEFile::unloadFile() {
    for (int i = 0; i < MAX_SECTION_COUNT; ++i) {
        if (ownsSectionData[i] && sections[i].RawData != nullptr) {
            GlobalFree(sections[i].RawData);
            sections[i].RawData = nullptr;
            ownsSectionData[i] = false;
        }
    }
    freeImportList(importTable);
    freeImportList(newImports);

    if (peMemory != nullptr) {
        VirtualFree(peMemory, 0, MEM_RELEASE);
        peMemory = nullptr;
    }
    peFileSize = 0;
    loaded = false;
}
//==============================================================================
void PEFile::buildImportTable() {
    DWORD sizeDlls = 0;
    DWORD sizeFunctions = 0;
    DWORD sizeStrings = 0;
    const DWORD newImportsSize = calcNewImportsSize(sizeDlls, sizeFunctions, sizeStrings);

    // Move the existing DLL descriptor list into the new import table section.
    DWORD oldImportDllsSize = 0;
    PE_IMPORT_DLL* importDll = &this->importTable;
    while (importDll != nullptr && importDll->DllName != nullptr) {
        oldImportDllsSize += sizeof(IMAGE_IMPORT_DESCRIPTOR);
        importDll = importDll->Next;
    }

    const int index = addSection(SECTION_IMPORT, oldImportDllsSize + newImportsSize, false);
    if (index < 0) {
        return;
    }

    const DWORD oldImportTableRVA = peHeaders.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    const DWORD oldImportTableOffset = rvaToOffset(oldImportTableRVA);
    if (oldImportDllsSize > 0 && oldImportTableOffset != 0) {
        CopyMemory(sections[index].RawData, peMemory + oldImportTableOffset, oldImportDllsSize);
    }

    char* newImportsData = buildNewImports(sectionTable[index].VirtualAddress + oldImportDllsSize);
    CopyMemory(sections[index].RawData + oldImportDllsSize, newImportsData, newImportsSize);
    delete[] newImportsData;

    peHeaders.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress = sectionTable[index].VirtualAddress;
    peHeaders.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size = sectionTable[index].SizeOfRawData;

    // Preserve DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT] so the Windows loader unprotects the original
    // read-only IAT in .rdata during snapping while keeping .text/.rdata non-writable.
    // Only if a target PE has no IAT directory at all, ensure the original FirstThunk section(s) are writable.
    if (peHeaders.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT].VirtualAddress == 0 &&
        oldImportDllsSize > 0 && oldImportTableOffset != 0) {
        const auto* desc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(peMemory + oldImportTableOffset);
        const DWORD descCount = oldImportDllsSize / sizeof(IMAGE_IMPORT_DESCRIPTOR);
        for (DWORD d = 0; d < descCount; ++d) {
            const DWORD ft = desc[d].FirstThunk;
            if (ft == 0) continue;
            for (WORD s = 0; s < peHeaders.FileHeader.NumberOfSections; ++s) {
                const DWORD vSize = sectionTable[s].Misc.VirtualSize != 0
                                        ? sectionTable[s].Misc.VirtualSize
                                        : sectionTable[s].SizeOfRawData;
                if (ft >= sectionTable[s].VirtualAddress && ft < sectionTable[s].VirtualAddress + vSize) {
                    sectionTable[s].Characteristics |= IMAGE_SCN_MEM_WRITE;
                    break;
                }
            }
        }
    }
}
//==============================================================================
char* PEFile::buildNewImports(DWORD baseRVA) {
    commit();

    IMAGE_IMPORT_DESCRIPTOR importDesc;
    IMAGE_THUNK_DATA32 importThunk;
    PE_IMPORT_DLL* importDll;
    PE_IMPORT_FUNCTION* importFunction;

    DWORD sizeDlls = 0;
    DWORD sizeFunctions = 0;
    DWORD sizeStrings = 0;
    const DWORD newImportsSize = calcNewImportsSize(sizeDlls, sizeFunctions, sizeStrings);
    DWORD offsetDlls = 0;
    DWORD offsetFunctions = sizeDlls;
    DWORD offsetStrings = sizeDlls + 2 * sizeFunctions;

    char* buffer = new char[newImportsSize]();

    importDll = &newImports;
    while (importDll != nullptr && importDll->DllName != nullptr) {
        ZeroMemory(&importDesc, sizeof(IMAGE_IMPORT_DESCRIPTOR));
        importDesc.OriginalFirstThunk = baseRVA + offsetFunctions;
        importDesc.FirstThunk = baseRVA + offsetFunctions + sizeFunctions;
        importDesc.Name = baseRVA + offsetStrings;
        const size_t dllLen = std::strlen(importDll->DllName);
        CopyMemory(buffer + offsetStrings, importDll->DllName, dllLen);
        offsetStrings += alignNumber(static_cast<DWORD>(dllLen) + 1, 2);

        CopyMemory(buffer + offsetDlls, &importDesc, sizeof(IMAGE_IMPORT_DESCRIPTOR));
        offsetDlls += sizeof(IMAGE_IMPORT_DESCRIPTOR);

        importFunction = importDll->Functions;
        while (importFunction != nullptr) {
            ZeroMemory(&importThunk, sizeof(IMAGE_THUNK_DATA32));
            if (importFunction->FunctionId != 0) {
                importThunk.u1.Ordinal = static_cast<DWORD>(importFunction->FunctionId) | IMAGE_ORDINAL_FLAG32;
            } else {
                importThunk.u1.AddressOfData = baseRVA + offsetStrings;
                const size_t fnLen = std::strlen(importFunction->FunctionName);
                CopyMemory(buffer + offsetStrings + 2, importFunction->FunctionName, fnLen);
                offsetStrings += 2 + alignNumber(static_cast<DWORD>(fnLen) + 1, 2);
            }

            CopyMemory(buffer + offsetFunctions, &importThunk, sizeof(IMAGE_THUNK_DATA32));
            CopyMemory(buffer + offsetFunctions + sizeFunctions, &importThunk, sizeof(IMAGE_THUNK_DATA32));
            offsetFunctions += sizeof(IMAGE_THUNK_DATA32);

            importFunction = importFunction->Next;
        }
        offsetFunctions += sizeof(IMAGE_THUNK_DATA32);

        importDll = importDll->Next;
    }

    return buffer;
}
//==============================================================================
DWORD PEFile::calcNewImportsSize(DWORD& sizeDlls, DWORD& sizeFunctions, DWORD& sizeStrings) const {
    const PE_IMPORT_DLL* importDll = &this->newImports;

    while (importDll != nullptr && importDll->DllName != nullptr) {
        sizeDlls += sizeof(IMAGE_IMPORT_DESCRIPTOR);
        sizeStrings += alignNumber(static_cast<DWORD>(std::strlen(importDll->DllName)) + 1, 2);
        const PE_IMPORT_FUNCTION* importFunction = importDll->Functions;
        while (importFunction != nullptr) {
            sizeFunctions += sizeof(IMAGE_THUNK_DATA32);
            if (importFunction->FunctionId == 0) {
                sizeStrings += 2 + alignNumber(static_cast<DWORD>(std::strlen(importFunction->FunctionName)) + 1, 2);
            }
            importFunction = importFunction->Next;
        }
        sizeFunctions += sizeof(IMAGE_THUNK_DATA32); // terminator thunk
        importDll = importDll->Next;
    }
    sizeDlls += sizeof(IMAGE_IMPORT_DESCRIPTOR); // terminator descriptor

    return sizeDlls + 2 * sizeFunctions + sizeStrings;
}
//==============================================================================
int PEFile::addSection(const char* name, DWORD size, bool isExecutable) {
    if (!loaded || peHeaders.FileHeader.NumberOfSections >= MAX_SECTION_COUNT) {
        return -1;
    }

    const WORD idx = peHeaders.FileHeader.NumberOfSections;
    PE_SECTION_DATA& newSection = sections[idx];
    PE_SECTION_HEADER& newSectionHeader = sectionTable[idx];
    const PE_SECTION_HEADER& lastSectionHeader = sectionTable[idx - 1];

    const DWORD sectionSize = alignNumber(size, peHeaders.OptionalHeader.FileAlignment);
    const DWORD virtualSize = alignNumber(sectionSize, peHeaders.OptionalHeader.SectionAlignment);

    const DWORD sectionOffset = alignNumber(lastSectionHeader.PointerToRawData + lastSectionHeader.SizeOfRawData,
                                            peHeaders.OptionalHeader.FileAlignment);
    const DWORD virtualOffset = alignNumber(lastSectionHeader.VirtualAddress + lastSectionHeader.Misc.VirtualSize,
                                            peHeaders.OptionalHeader.SectionAlignment);

    ZeroMemory(&newSectionHeader, sizeof(IMAGE_SECTION_HEADER));
    const size_t nameLen = std::strlen(name);
    CopyMemory(newSectionHeader.Name, name, nameLen > 8 ? 8 : nameLen);

    newSectionHeader.PointerToRawData = sectionOffset;
    newSectionHeader.VirtualAddress = virtualOffset;
    newSectionHeader.SizeOfRawData = sectionSize;
    newSectionHeader.Misc.VirtualSize = virtualSize;
    newSectionHeader.Characteristics =
        IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_CNT_INITIALIZED_DATA;

    if (isExecutable) {
        newSectionHeader.Characteristics |= IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE;
    }

    newSection.RawData = static_cast<char*>(GlobalAlloc(GMEM_FIXED | GMEM_ZEROINIT, sectionSize));
    newSection.Size = sectionSize;
    ownsSectionData[idx] = true;

    peHeaders.FileHeader.NumberOfSections++;
    if (reservedData.Size >= sizeof(IMAGE_SECTION_HEADER)) {
        reservedData.Size -= sizeof(IMAGE_SECTION_HEADER);
    } else {
        reservedData.Size = 0;
    }

    return static_cast<int>(idx);
}
//==============================================================================
void PEFile::addImport(const char* dllName, const char* const* functions, int functionCount) {
    if (!dllName || !functions || functionCount <= 0) {
        return;
    }

    PE_IMPORT_DLL* importDll = &this->newImports;
    if (newImports.DllName != nullptr) {
        while (importDll->Next != nullptr) {
            importDll = importDll->Next;
        }
        importDll->Next = new PE_IMPORT_DLL();
        ZeroMemory(importDll->Next, sizeof(PE_IMPORT_DLL));
        importDll = importDll->Next;
    }

    importDll->DllName = dllName;
    importDll->Functions = new PE_IMPORT_FUNCTION();
    ZeroMemory(importDll->Functions, sizeof(PE_IMPORT_FUNCTION));
    importDll->Next = nullptr;

    PE_IMPORT_FUNCTION* importFunction = importDll->Functions;
    importFunction->FunctionName = functions[0];
    for (int i = 1; i < functionCount; ++i) {
        importFunction->Next = new PE_IMPORT_FUNCTION();
        ZeroMemory(importFunction->Next, sizeof(PE_IMPORT_FUNCTION));
        importFunction = importFunction->Next;
        importFunction->FunctionName = functions[i];
    }
    importFunction->Next = nullptr;
}
//==============================================================================
DWORD PEFile::alignNumber(DWORD number, DWORD alignment) {
    if (alignment == 0 || number == 0) {
        return number;
    }
    const DWORD rem = number % alignment;
    return rem == 0 ? number : (number + alignment - rem);
}
//==============================================================================
DWORD PEFile::rvaToOffset(DWORD rva) const {
    for (WORD i = 0; i < peHeaders.FileHeader.NumberOfSections; ++i) {
        const DWORD vSize = sectionTable[i].Misc.VirtualSize != 0
                                ? sectionTable[i].Misc.VirtualSize
                                : sectionTable[i].SizeOfRawData;
        if (rva >= sectionTable[i].VirtualAddress &&
            rva < sectionTable[i].VirtualAddress + vSize) {
            return sectionTable[i].PointerToRawData + (rva - sectionTable[i].VirtualAddress);
        }
    }
    return 0;
}
//==============================================================================
DWORD PEFile::offsetToRVA(DWORD offset) const {
    for (WORD i = 0; i < peHeaders.FileHeader.NumberOfSections; ++i) {
        if (offset >= sectionTable[i].PointerToRawData &&
            offset < sectionTable[i].PointerToRawData + sectionTable[i].SizeOfRawData) {
            return sectionTable[i].VirtualAddress + (offset - sectionTable[i].PointerToRawData);
        }
    }
    return 0;
}
//==============================================================================
void PEFile::commit() {
    fixReservedData();
    fixHeaders();
    fixSectionTable();
}
//==============================================================================
void PEFile::fixReservedData() {
    DWORD dirIndex = 0;
    for (dirIndex = 0; dirIndex < peHeaders.OptionalHeader.NumberOfRvaAndSizes; ++dirIndex) {
        if (dirIndex == IMAGE_DIRECTORY_ENTRY_SECURITY || dirIndex == IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT) {
            continue;
        }
        const DWORD rva = peHeaders.OptionalHeader.DataDirectory[dirIndex].VirtualAddress;
        if (rva > 0 && rva >= reservedData.Offset && rva < reservedData.Offset + reservedData.Size) {
            break;
        }
    }

    if (dirIndex == peHeaders.OptionalHeader.NumberOfRvaAndSizes) {
        return;
    }

    const int sectionIndex = addSection(SECTION_RESERV, reservedData.Size, false);
    if (sectionIndex < 0) {
        return;
    }
    CopyMemory(sections[sectionIndex].RawData, reservedData.RawData, reservedData.Size);

    for (dirIndex = 0; dirIndex < peHeaders.OptionalHeader.NumberOfRvaAndSizes; ++dirIndex) {
        if (dirIndex == IMAGE_DIRECTORY_ENTRY_SECURITY || dirIndex == IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT) {
            continue;
        }
        const DWORD rva = peHeaders.OptionalHeader.DataDirectory[dirIndex].VirtualAddress;
        if (rva > 0 && rva >= reservedData.Offset && rva < reservedData.Offset + reservedData.Size) {
            peHeaders.OptionalHeader.DataDirectory[dirIndex].VirtualAddress +=
                sectionTable[sectionIndex].VirtualAddress - reservedData.Offset;
        }
    }

    reservedData.Size = 0;
}
//==============================================================================
void PEFile::fixHeaders() {
    peHeaders.OptionalHeader.SizeOfHeaders = alignNumber(
        static_cast<DWORD>(dosHeader.PEHeaderOffset) +
            static_cast<DWORD>(sizeof(DWORD)) +
            static_cast<DWORD>(sizeof(IMAGE_FILE_HEADER)) +
            static_cast<DWORD>(peHeaders.FileHeader.SizeOfOptionalHeader) +
            static_cast<DWORD>(peHeaders.FileHeader.NumberOfSections) * sizeof(PE_SECTION_HEADER),
        peHeaders.OptionalHeader.FileAlignment);

    DWORD imageSize = peHeaders.OptionalHeader.SizeOfHeaders;
    for (WORD i = 0; i < peHeaders.FileHeader.NumberOfSections; ++i) {
        imageSize += alignNumber(sectionTable[i].Misc.VirtualSize, peHeaders.OptionalHeader.SectionAlignment);
    }
    peHeaders.OptionalHeader.SizeOfImage = alignNumber(imageSize, peHeaders.OptionalHeader.SectionAlignment);

    peHeaders.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT].VirtualAddress = 0;
    peHeaders.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT].Size = 0;
}
//==============================================================================
void PEFile::fixSectionTable() {
    DWORD offset = peHeaders.OptionalHeader.SizeOfHeaders;
    for (WORD i = 0; i < peHeaders.FileHeader.NumberOfSections; ++i) {
        offset = alignNumber(offset, peHeaders.OptionalHeader.FileAlignment);
        sectionTable[i].PointerToRawData = offset;
        offset += sectionTable[i].SizeOfRawData;
    }
}
//==============================================================================
