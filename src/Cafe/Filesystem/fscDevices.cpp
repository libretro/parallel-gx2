#include "Cafe/Filesystem/fsc.h"
#include "Cafe/Filesystem/fsc_device.h"
#include "Cafe/Filesystem/FST/FST.h"
#include "util/helpers/PoolNew.h"

// The devices are C (fsc_device.h); fsc.cpp reaches them through these.

static_assert(sizeof(FSCDirEntry) == sizeof(fsc_dir_entry_t), "FSCDirEntry is fsc_dir_entry_t");
static_assert(offsetof(FSCDirEntry, isDirectory) == offsetof(fsc_dir_entry_t, is_dir));
static_assert(offsetof(FSCDirEntry, isFile) == offsetof(fsc_dir_entry_t, is_file));
static_assert(offsetof(FSCDirEntry, fileSize) == offsetof(fsc_dir_entry_t, size));
static_assert((unsigned)FSC_ACCESS_FLAG::READ_PERMISSION == FSC_ACCESS_READ);
static_assert((unsigned)FSC_ACCESS_FLAG::WRITE_PERMISSION == FSC_ACCESS_WRITE);
static_assert((unsigned)FSC_ACCESS_FLAG::FILE_ALLOW_CREATE == FSC_ACCESS_ALLOW_CREATE);
static_assert((unsigned)FSC_ACCESS_FLAG::FILE_ALWAYS_CREATE == FSC_ACCESS_ALWAYS_CREATE);
static_assert((unsigned)FSC_ACCESS_FLAG::OPEN_DIR == FSC_ACCESS_OPEN_DIR);
static_assert((unsigned)FSC_ACCESS_FLAG::OPEN_FILE == FSC_ACCESS_OPEN_FILE);
static_assert((unsigned)FSC_ACCESS_FLAG::IS_APPEND == FSC_ACCESS_APPEND);

void fsc_dev_log(const char* line)
{
	cemuLog_log(LogType::Force, "{}", line);
}

// A file a device opened, in storage of its own; each size from a pool of
// its own (PoolNew.h), so opening one allocates nothing
template<unsigned Storage>
class FSCDeviceFile : public FSCVirtualFile
{
public:
	~FSCDeviceFile() override
	{
		if (m_open)
			File()->ops->close(File());
	}

	// what the device opens, into this file's own storage
	bool Open(const fsc_device_ops_t& ops, void* ctx, std::string_view path, FSC_ACCESS_FLAG accessFlags, int32_t* status)
	{
		m_open = ops.open(ctx, path.data(), path.size(), (unsigned)accessFlags, status, m_storage);
		return m_open;
	}

	fsc_file_t* File() { return (fsc_file_t*)m_storage; }

	sint32 fscGetType() override { return File()->type; }
	uint64 fscQueryValueU64(uint32 id) override { return File()->ops->query(File(), id); }

	uint32 fscWriteData(void* buffer, uint32 size) override
	{
		if (!File()->ops->write)
		{
			cemu_assert_error(); // read-only
			return 0;
		}
		return File()->ops->write(File(), buffer, size);
	}

	uint32 fscReadData(void* buffer, uint32 size) override { return File()->ops->read(File(), buffer, size); }
	void fscSetSeek(uint64 seek) override { File()->ops->set_seek(File(), seek); }
	uint64 fscGetSeek() override { return File()->ops->get_seek(File()); }

	void fscSetFileLength(uint64 endOffset) override
	{
		if (!File()->ops->set_length)
		{
			cemu_assert_error(); // read-only
			return;
		}
		File()->ops->set_length(File(), endOffset);
	}

	bool fscDirNext(FSCDirEntry* dirEntry) override
	{
		return File()->ops->dir_next(File(), (fsc_dir_entry_t*)dirEntry);
	}

	void fscFlush() override
	{
		if (File()->ops->flush)
			File()->ops->flush(File());
	}

private:
	alignas(16) unsigned char m_storage[Storage];
	bool m_open{false};
};

class FSCDeviceFileSmall final : public FSCDeviceFile<FSC_FILE_STORAGE_SMALL>, public PoolNew<FSCDeviceFileSmall> {};
class FSCDeviceFileLarge final : public FSCDeviceFile<FSC_FILE_STORAGE_LARGE>, public PoolNew<FSCDeviceFileLarge> {};

// f opened by the device, or deleted
template<typename File>
static FSCVirtualFile* FSCOpenInto(File* f, const fsc_device_ops_t& ops, void* ctx, std::string_view path, FSC_ACCESS_FLAG accessFlags, sint32* fscStatus)
{
	int32_t status = FSC_STATUS_UNDEFINED;
	if (!f->Open(ops, ctx, path, accessFlags, &status))
	{
		delete f;
		f = nullptr;
	}
	*fscStatus = status;
	return f;
}


// one device's file opened, or nullptr and the status
static FSCVirtualFile* FSCOpenOn(const fsc_device_ops_t& ops, void* ctx, std::string_view path, FSC_ACCESS_FLAG accessFlags, sint32* fscStatus)
{
	if (ops.storage <= FSC_FILE_STORAGE_SMALL)
		return FSCOpenInto(new FSCDeviceFileSmall(), ops, ctx, path, accessFlags, fscStatus);
	cemu_assert(ops.storage <= FSC_FILE_STORAGE_LARGE);
	return FSCOpenInto(new FSCDeviceFileLarge(), ops, ctx, path, accessFlags, fscStatus);
}

// A C device as fsc.cpp mounts one. fsc hands it paths that end with a NUL
// past their view (FSCDevicePath, fsc.cpp).
class FSCDeviceFromC : public fscDeviceC
{
public:
	explicit FSCDeviceFromC(const fsc_device_ops_t& ops) : m_ops(ops) {}

	FSCVirtualFile* fscDeviceOpenByPath(std::string_view path, FSC_ACCESS_FLAG accessFlags, void* ctx, sint32* fscStatus) override
	{
		return FSCOpenOn(m_ops, ctx, path, accessFlags, fscStatus);
	}

	bool fscDeviceCreateDir(std::string_view path, void* ctx, sint32* fscStatus) override
	{
		if (!m_ops.create_dir)
			return fscDeviceC::fscDeviceCreateDir(path, ctx, fscStatus);
		int32_t status;
		const bool r = m_ops.create_dir(ctx, path.data(), &status);
		*fscStatus = status;
		return r;
	}

	bool fscDeviceRemoveFileOrDir(std::string_view path, void* ctx, sint32* fscStatus) override
	{
		if (!m_ops.remove)
			return fscDeviceC::fscDeviceRemoveFileOrDir(path, ctx, fscStatus);
		int32_t status;
		const bool r = m_ops.remove(ctx, path.data(), &status);
		*fscStatus = status;
		return r;
	}

	bool fscDeviceRename(std::string_view srcPath, std::string_view dstPath, void* ctx, sint32* fscStatus) override
	{
		if (!m_ops.rename)
			return fscDeviceC::fscDeviceRename(srcPath, dstPath, ctx, fscStatus);
		int32_t status;
		const bool r = m_ops.rename(ctx, srcPath.data(), dstPath.data(), &status);
		*fscStatus = status;
		return r;
	}

private:
	const fsc_device_ops_t& m_ops;
};

static FSCDeviceFromC s_deviceHost(fsc_dev_host);
static FSCDeviceFromC s_deviceWud(fsc_dev_wud);
static FSCDeviceFromC s_deviceWua(fsc_dev_wua);
static FSCDeviceFromC s_deviceWuhb(fsc_dev_wuhb);

FSCVirtualFile* FSCHostFile_Open(const char* utf8Path, FSC_ACCESS_FLAG accessFlags, sint32& fscStatus)
{
	return FSCOpenOn(fsc_dev_host, nullptr, std::string_view(utf8Path), accessFlags, &fscStatus);
}

bool FSCDeviceHostFS_Mount(std::string_view mountPath, std::string_view hostTargetPath, sint32 priority)
{
	return fsc_mount(mountPath, hostTargetPath, &s_deviceHost, nullptr, priority) == FSC_STATUS_OK;
}

bool FSCDeviceWUD_Mount(std::string_view mountPath, std::string_view destinationBaseDir, FSTVolume* mountedVolume, sint32 priority)
{
	return fsc_mount(mountPath, destinationBaseDir, &s_deviceWud, mountedVolume->GetCVolume(), priority) == FSC_STATUS_OK;
}

bool FSCDeviceWUA_Mount(std::string_view mountPath, std::string_view destinationBaseDir, struct zarchive* archive, sint32 priority)
{
	return fsc_mount(mountPath, destinationBaseDir, &s_deviceWua, archive, priority) == FSC_STATUS_OK;
}

bool FSCDeviceWUHB_Mount(std::string_view mountPath, std::string_view destinationBaseDir, struct wuhb* wuhbReader, sint32 priority)
{
	return fsc_mount(mountPath, destinationBaseDir, &s_deviceWuhb, wuhbReader, priority) == FSC_STATUS_OK;
}
