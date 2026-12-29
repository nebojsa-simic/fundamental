/*
 * Windows AMD64 fixtures for the config INI writer tests.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <aclapi.h>
#include <accctrl.h>

#include <stdint.h>

#include "fundamental/filesystem/filesystem.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../../arch/file/windows-amd64/fileHandle.h"
#include "../seam_path.h"
#include "platform_tests.h"

static int seam_join(char *out, size_t out_size, const char *a, const char *b)
{
	return fun_error_is_ok(fun_string_join(a, b, out, out_size).error);
}

#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif

static int win_token_elevated(void)
{
	HANDLE token = NULL;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
		return 0;
	TOKEN_ELEVATION elevation;
	DWORD size = 0;
	BOOL ok = GetTokenInformation(token, TokenElevation, &elevation,
								  sizeof(elevation), &size);
	CloseHandle(token);
	return ok && elevation.TokenIsElevated != 0;
}

int fun_test_ini_write_is_privileged(void)
{
	return win_token_elevated();
}

int fun_test_ini_write_can_symlink(void)
{
	static int probed = -1;
	if (probed >= 0)
		return probed;
	char dir[MAX_PATH * 3 + 1];
	if (!test_seam_get_temp_path_utf8(dir, sizeof dir)) {
		probed = 0;
		return probed;
	}
	char link[1024];
	char pid_text[32];
	char part[1024];
	char part2[1024];
	if (fun_error_is_error(fun_string_from_int((int64_t)GetCurrentProcessId(),
											   10, pid_text, sizeof(pid_text))
							   .error) ||
		!seam_join(part, sizeof(part), dir, "fun_symlink_probe_") ||
		!seam_join(part2, sizeof(part2), part, pid_text) ||
		!seam_join(link, sizeof(link), part2, ".tmp")) {
		probed = 0;
		return probed;
	}
	(void)test_seam_delete_file_utf8(link);
	int ok = fun_test_ini_write_make_symlink("fun_symlink_probe_target", link);
	if (ok)
		(void)test_seam_delete_file_utf8(link);
	probed = ok;
	return probed;
}

int fun_test_ini_write_can_fifo(void)
{
	return 0;
}

int fun_test_ini_write_can_foreign_owner(void)
{
	return 0;
}

int fun_test_ini_write_path_exists(const char *path)
{
	if (!path || path[0] == '\0')
		return 0;
	char scratch[1024];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path parsed;
	if (!test_seam_path_from_cstr(path, &parsed, scratch, sizeof(scratch),
								  components))
		return 0;
	boolResult result = fun_path_exists(parsed);
	return fun_error_is_ok(result.error) && result.value;
}

int fun_test_ini_write_make_scratch_dir(const char *name, char *out,
										size_t out_size)
{
	if (!name || !out || out_size == 0)
		return 0;
	char temp[MAX_PATH * 3 + 1];
	if (!test_seam_get_temp_path_utf8(temp, sizeof temp))
		return 0;
	char pid_text[32];
	char part[1024];
	char part2[1024];
	char part3[1024];
	if (fun_error_is_error(fun_string_from_int((int64_t)GetCurrentProcessId(),
											   10, pid_text, sizeof(pid_text))
							   .error))
		return 0;
	if (!seam_join(part, sizeof(part), temp, "funiint_") ||
		!seam_join(part2, sizeof(part2), part, name) ||
		!seam_join(part3, sizeof(part3), part2, "_") ||
		!seam_join(out, out_size, part3, pid_text))
		return 0;
	(void)fun_test_ini_write_remove_tree(out);
	return fun_test_ini_write_make_dir(out);
}

int fun_test_ini_write_make_dir(const char *path)
{
	if (!path || path[0] == '\0')
		return 0;
	char scratch[1024];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path parsed;
	if (!test_seam_path_from_cstr(path, &parsed, scratch, sizeof(scratch),
								  components))
		return 0;
	return fun_error_is_ok(fun_filesystem_create_directory(parsed));
}

static int fun_test_ini_write_make_dirs(const char *path)
{
	return fun_test_ini_write_make_dir(path);
}

#define SEAM_REMOVE_MAX_DIRS 128

static int win_remove_tree_path(const char *path)
{
	if (!path || path[0] == '\0')
		return 0;
	wchar_t wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide, MAX_PATH))
		return 0;
	DWORD attrs = GetFileAttributesW(wide);
	if (attrs == INVALID_FILE_ATTRIBUTES) {
		DWORD err = GetLastError();
		return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND;
	}
	if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
		SetFileAttributesW(wide, FILE_ATTRIBUTE_NORMAL);
		return DeleteFileW(wide) != 0;
	}
	if (attrs & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
				 FILE_ATTRIBUTE_SYSTEM))
		SetFileAttributesW(wide,
						   FILE_ATTRIBUTE_NORMAL | FILE_ATTRIBUTE_DIRECTORY);

	char scratch[1024];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path root;
	if (!test_seam_path_from_cstr(path, &root, scratch, sizeof(scratch),
								  components))
		return 0;

	static char dirs[SEAM_REMOVE_MAX_DIRS][1024];
	int dir_count = 0;
	fun_string_copy(path, dirs[dir_count], sizeof(dirs[dir_count]));
	dir_count++;

	MemoryResult work = fun_memory_allocate(fun_filesystem_walk_memory_size());
	if (fun_error_is_error(work.error))
		return 0;
	int ok = 1;
	FunWalkState state;
	if (fun_error_is_ok(fun_filesystem_walk_init(&state, work.value, root))) {
		FileEntry entry;
		boolResult next;
		while ((next = fun_filesystem_walk_next(&state, &entry, false)).value) {
			char entry_path[1024];
			if (fun_error_is_error(fun_path_to_string(entry.path, entry_path,
													  sizeof(entry_path)))) {
				ok = 0;
				continue;
			}
			String entry_text = entry_path;
			char shifted_path[1024];
			StringLength entry_len = fun_string_length(entry_path);
			if (entry_len >= 3 && entry_path[0] == '\\' &&
				entry_path[1] != '\\' && entry_path[2] == ':') {
				if (fun_error_is_error(fun_string_substring(
										   entry_path, 1, (size_t)entry_len - 1,
										   shifted_path, sizeof(shifted_path))
										   .error)) {
					ok = 0;
					continue;
				}
				entry_text = shifted_path;
			}
			wchar_t wide_entry[MAX_PATH];
			if (!test_seam_utf8_to_wide(entry_text, wide_entry, MAX_PATH)) {
				ok = 0;
				continue;
			}
			if (entry.is_directory) {
				SetFileAttributesW(wide_entry, FILE_ATTRIBUTE_NORMAL |
												   FILE_ATTRIBUTE_DIRECTORY);
				if (dir_count < SEAM_REMOVE_MAX_DIRS) {
					fun_string_copy(entry_text, dirs[dir_count],
									sizeof(dirs[dir_count]));
					dir_count++;
				} else {
					ok = 0;
				}
			} else {
				SetFileAttributesW(wide_entry, FILE_ATTRIBUTE_NORMAL);
				if (!DeleteFileW(wide_entry))
					ok = 0;
			}
		}
		fun_filesystem_walk_close(&state);
	} else {
		ok = 0;
	}
	fun_memory_free(&work.value);

	for (int i = dir_count - 1; i >= 0; i--) {
		char dir_scratch[1024];
		const char *dir_components[FUN_PATH_MAX_COMPONENTS];
		Path dir_path;
		if (!test_seam_path_from_cstr(dirs[i], &dir_path, dir_scratch,
									  sizeof(dir_scratch), dir_components) ||
			!fun_error_is_ok(fun_filesystem_remove_directory(dir_path)))
			ok = 0;
	}
	return ok;
}

int fun_test_ini_write_remove_tree(const char *path)
{
	if (!path)
		return 0;
	wchar_t wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide, MAX_PATH))
		return 0;
	SetFileAttributesW(wide, FILE_ATTRIBUTE_NORMAL);
	return win_remove_tree_path(path);
}

static SID *win_everyone_sid(SID *storage, DWORD *size)
{
	*size = SECURITY_MAX_SID_SIZE;
	if (!CreateWellKnownSid(WinWorldSid, NULL, storage, size))
		return NULL;
	return storage;
}

static int win_set_dacl(const char *path, int deny_read_or_write,
						int readonly_dir)
{
	wchar_t wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide, MAX_PATH))
		return 0;
	SID sid_storage;
	DWORD sid_size = 0;
	SID *sid = win_everyone_sid(&sid_storage, &sid_size);
	if (!sid)
		return 0;

	DWORD acl_storage[128];
	ACL *acl = (ACL *)acl_storage;
	DWORD acl_size = sizeof(acl_storage);
	if (!InitializeAcl(acl, acl_size, ACL_REVISION))
		return 0;

	if (readonly_dir) {
		if (!AddAccessDeniedAceEx(
				acl, ACL_REVISION, SUB_CONTAINERS_AND_OBJECTS_INHERIT,
				FILE_ADD_FILE | FILE_ADD_SUBDIRECTORY | FILE_WRITE_DATA |
					FILE_APPEND_DATA | DELETE,
				sid))
			return 0;
		if (!AddAccessAllowedAceEx(
				acl, ACL_REVISION, SUB_CONTAINERS_AND_OBJECTS_INHERIT,
				FILE_GENERIC_READ | FILE_GENERIC_EXECUTE, sid))
			return 0;
	} else if (deny_read_or_write) {
		if (!AddAccessDeniedAceEx(acl, ACL_REVISION, 0, FILE_GENERIC_READ, sid))
			return 0;
		if (!AddAccessAllowedAceEx(acl, ACL_REVISION, 0, FILE_ALL_ACCESS, sid))
			return 0;
	} else {
		if (!AddAccessAllowedAceEx(acl, ACL_REVISION,
								   SUB_CONTAINERS_AND_OBJECTS_INHERIT,
								   FILE_ALL_ACCESS, sid))
			return 0;
	}

	DWORD result = SetNamedSecurityInfoW(
		wide, SE_FILE_OBJECT,
		DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, NULL,
		NULL, acl, NULL);
	return result == ERROR_SUCCESS;
}

int fun_test_ini_write_set_dir_readonly(const char *path, int readonly)
{
	if (!path)
		return 0;
	if (!win_set_dacl(path, 0, readonly))
		return 0;
	return 1;
}

int fun_test_ini_write_set_mode(const char *path, uint32_t mode)
{
	(void)path;
	(void)mode;
	return 0;
}

int fun_test_ini_write_get_mode(const char *path, uint32_t *mode)
{
	(void)path;
	(void)mode;
	return 0;
}

int fun_test_ini_write_set_owner(const char *path, uint32_t uid, uint32_t gid)
{
	(void)path;
	(void)uid;
	(void)gid;
	return 0;
}

int fun_test_ini_write_get_owner(const char *path, uint32_t *uid, uint32_t *gid)
{
	(void)path;
	(void)uid;
	(void)gid;
	return 0;
}

int fun_test_ini_write_make_unreadable(const char *path)
{
	if (!path)
		return 0;
	return win_set_dacl(path, 1, 0);
}

int fun_test_ini_write_restore_readable(const char *path)
{
	if (!path)
		return 0;
	return win_set_dacl(path, 0, 0);
}

int fun_test_ini_write_make_fifo(const char *path)
{
	(void)path;
	return 0;
}

int fun_test_ini_write_make_symlink(const char *target, const char *link_path)
{
	if (!target || !link_path)
		return 0;
	wchar_t wide_target[MAX_PATH];
	wchar_t wide_link[MAX_PATH];
	if (!test_seam_utf8_to_wide(target, wide_target, MAX_PATH) ||
		!test_seam_utf8_to_wide(link_path, wide_link, MAX_PATH))
		return 0;
	if (CreateSymbolicLinkW(wide_link, wide_target, 0x2))
		return 1;
	return CreateSymbolicLinkW(wide_link, wide_target, 0) != 0;
}

int fun_test_ini_write_make_hidden_dacl(const char *path)
{
	if (!path)
		return 0;
	wchar_t wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide, MAX_PATH))
		return 0;
	SID sid_storage;
	DWORD sid_size = 0;
	SID *sid = win_everyone_sid(&sid_storage, &sid_size);
	if (!sid)
		return 0;
	DWORD acl_storage[128];
	ACL *acl = (ACL *)acl_storage;
	if (!InitializeAcl(acl, sizeof(acl_storage), ACL_REVISION))
		return 0;
	if (!AddAccessAllowedAceEx(acl, ACL_REVISION, 0, FILE_ALL_ACCESS, sid))
		return 0;
	DWORD result = SetNamedSecurityInfoW(
		wide, SE_FILE_OBJECT,
		DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, NULL,
		NULL, acl, NULL);
	if (result != ERROR_SUCCESS)
		return 0;
	DWORD attrs = GetFileAttributesW(wide);
	if (attrs == INVALID_FILE_ATTRIBUTES)
		return 0;
	if (!SetFileAttributesW(wide, attrs | FILE_ATTRIBUTE_HIDDEN))
		return 0;
	return 1;
}

static int win_set_single_ace_dacl(const char *path, DWORD mask,
								   DWORD ace_flags)
{
	if (!path)
		return 0;
	wchar_t wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide, MAX_PATH))
		return 0;
	SID sid_storage;
	DWORD sid_size = 0;
	SID *sid = win_everyone_sid(&sid_storage, &sid_size);
	if (!sid)
		return 0;
	DWORD acl_storage[128];
	ACL *acl = (ACL *)acl_storage;
	if (!InitializeAcl(acl, sizeof(acl_storage), ACL_REVISION))
		return 0;
	if (!AddAccessAllowedAceEx(acl, ACL_REVISION, ace_flags, mask, sid))
		return 0;
	DWORD result = SetNamedSecurityInfoW(
		wide, SE_FILE_OBJECT,
		DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, NULL,
		NULL, acl, NULL);
	return result == ERROR_SUCCESS;
}

int fun_test_ini_write_set_writable_no_delete_file(const char *path)
{
	return win_set_single_ace_dacl(path, FILE_GENERIC_READ | FILE_GENERIC_WRITE,
								   0);
}

int fun_test_ini_write_set_create_no_delete_dir(const char *path)
{
	return win_set_single_ace_dacl(
		path, FILE_GENERIC_READ | FILE_GENERIC_WRITE | FILE_GENERIC_EXECUTE, 0);
}

int fun_test_ini_write_make_alt_dacl(const char *path)
{
	if (!path)
		return 0;
	wchar_t wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide, MAX_PATH))
		return 0;
	SID sid_storage;
	DWORD sid_size = 0;
	SID *sid = win_everyone_sid(&sid_storage, &sid_size);
	if (!sid)
		return 0;
	DWORD acl_storage[128];
	ACL *acl = (ACL *)acl_storage;
	if (!InitializeAcl(acl, sizeof(acl_storage), ACL_REVISION))
		return 0;
	if (!AddAccessAllowedAceEx(acl, ACL_REVISION, 0, FILE_ALL_ACCESS, sid))
		return 0;
	if (!AddAccessAllowedAceEx(acl, ACL_REVISION, 0, FILE_GENERIC_READ, sid))
		return 0;
	DWORD result = SetNamedSecurityInfoW(
		wide, SE_FILE_OBJECT,
		DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, NULL,
		NULL, acl, NULL);
	return result == ERROR_SUCCESS;
}

int fun_test_ini_write_directory_identity_is_nonregular(const char *path)
{
	FileHandleIdentity id = { 0 };
	ErrorResult err = file_handle_directory_identity(path, &id);
	return err.code == ERROR_CODE_FILE_NOT_REGULAR;
}

int fun_test_ini_write_check_hidden_dacl(const char *path)
{
	if (!path)
		return 0;
	wchar_t wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide, MAX_PATH))
		return 0;
	DWORD attrs = GetFileAttributesW(wide);
	if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_HIDDEN))
		return 0;

	PACL dacl = NULL;
	PSECURITY_DESCRIPTOR descriptor = NULL;
	DWORD result = GetNamedSecurityInfoW(wide, SE_FILE_OBJECT,
										 DACL_SECURITY_INFORMATION, NULL, NULL,
										 &dacl, NULL, &descriptor);
	if (result != ERROR_SUCCESS || !dacl) {
		if (descriptor)
			LocalFree(descriptor);
		return 0;
	}
	int ok = 0;
	ACL_SIZE_INFORMATION info;
	if (GetAclInformation(dacl, &info, sizeof(info), AclSizeInformation) &&
		info.AceCount == 1) {
		LPVOID raw_ace = NULL;
		if (GetAce(dacl, 0, &raw_ace) && raw_ace) {
			ACCESS_ALLOWED_ACE *ace = (ACCESS_ALLOWED_ACE *)raw_ace;
			SID sid_storage;
			DWORD sid_size = 0;
			SID *everyone = win_everyone_sid(&sid_storage, &sid_size);
			if (everyone && ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
				ace->Mask == FILE_ALL_ACCESS &&
				EqualSid((SID *)&ace->SidStart, everyone))
				ok = 1;
		}
	}
	LocalFree(descriptor);
	return ok;
}

static int win_compare_dacls(PACL first, PACL second)
{
	if (!first || !second)
		return first == second;
	ACL_SIZE_INFORMATION first_info;
	ACL_SIZE_INFORMATION second_info;
	if (!GetAclInformation(first, &first_info, sizeof(first_info),
						   AclSizeInformation) ||
		!GetAclInformation(second, &second_info, sizeof(second_info),
						   AclSizeInformation))
		return 0;
	if (first_info.AceCount != second_info.AceCount ||
		first_info.AclBytesInUse != second_info.AclBytesInUse)
		return 0;
	for (DWORD i = 0; i < first_info.AceCount; i++) {
		LPVOID first_ace = NULL;
		LPVOID second_ace = NULL;
		if (!GetAce(first, i, &first_ace) || !GetAce(second, i, &second_ace) ||
			!first_ace || !second_ace)
			return 0;
		ACE_HEADER *first_header = (ACE_HEADER *)first_ace;
		ACE_HEADER *second_header = (ACE_HEADER *)second_ace;
		if (first_header->AceType != second_header->AceType ||
			first_header->AceFlags != second_header->AceFlags ||
			first_header->AceSize != second_header->AceSize)
			return 0;
		const unsigned char *a = (const unsigned char *)first_ace;
		const unsigned char *b = (const unsigned char *)second_ace;
		for (WORD j = 0; j < first_header->AceSize; j++) {
			if (a[j] != b[j])
				return 0;
		}
	}
	return 1;
}

int fun_test_ini_write_dacl_equal(const char *first, const char *second)
{
	if (!first || !second)
		return 0;
	wchar_t first_wide[MAX_PATH];
	wchar_t second_wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(first, first_wide, MAX_PATH) ||
		!test_seam_utf8_to_wide(second, second_wide, MAX_PATH))
		return 0;
	PACL first_dacl = NULL;
	PACL second_dacl = NULL;
	PSECURITY_DESCRIPTOR first_descriptor = NULL;
	PSECURITY_DESCRIPTOR second_descriptor = NULL;
	DWORD first_result = GetNamedSecurityInfoW(first_wide, SE_FILE_OBJECT,
											   DACL_SECURITY_INFORMATION, NULL,
											   NULL, &first_dacl, NULL,
											   &first_descriptor);
	DWORD second_result = GetNamedSecurityInfoW(second_wide, SE_FILE_OBJECT,
												DACL_SECURITY_INFORMATION, NULL,
												NULL, &second_dacl, NULL,
												&second_descriptor);
	int equal = first_result == ERROR_SUCCESS &&
				second_result == ERROR_SUCCESS &&
				win_compare_dacls(first_dacl, second_dacl);
	if (first_descriptor)
		LocalFree(first_descriptor);
	if (second_descriptor)
		LocalFree(second_descriptor);
	return equal;
}

int fun_test_ini_write_make_near_limit_dir(const char *base_dir,
										   size_t target_len, char *out,
										   size_t out_size)
{
	if (!base_dir || !out || out_size == 0)
		return 0;
	size_t base_len = (size_t)fun_string_length(base_dir);
	if (base_len == 0 || base_len >= target_len || target_len + 1 > out_size ||
		target_len + 1 >= 1024)
		return 0;
	size_t pos = base_len;
	fun_memory_copy((Memory)base_dir, (Memory)out, base_len);
	if (out[pos - 1] != '/' && out[pos - 1] != '\\') {
		if (pos + 1 > target_len)
			return 0;
		out[pos++] = '\\';
	}
	size_t remaining = target_len - pos;
	while (remaining > 0) {
		size_t comp_len = remaining > 255 ? 200 : remaining;
		if (pos + comp_len >= out_size)
			return 0;
		for (size_t i = 0; i < comp_len; i++)
			out[pos + i] = 'a';
		pos += comp_len;
		remaining -= comp_len;
		if (remaining > 0) {
			out[pos++] = '\\';
			remaining--;
		}
	}
	out[pos] = '\0';
	if (!fun_test_ini_write_make_dirs(out))
		return 0;
	return 1;
}

uint64_t fun_test_ini_write_current_pid(void)
{
	return (uint64_t)GetCurrentProcessId();
}

static size_t decimal_digits(uint64_t value)
{
	size_t digits = 1;
	while (value >= 10) {
		value /= 10;
		digits++;
	}
	return digits;
}

static int candidate_prefix_len(const char *target_path, size_t *prefix_len)
{
	if (!target_path)
		return 0;
	size_t len = (size_t)fun_string_length(target_path);
	size_t last = 0;
	int found = 0;
	for (size_t i = 0; i < len; i++) {
		if (target_path[i] == '/' || target_path[i] == '\\') {
			last = i;
			found = 1;
		}
	}
	if (!found)
		return 0;
	*prefix_len = last + 1;
	return 1;
}

size_t fun_test_ini_write_candidate_len(const char *target_path,
										unsigned attempt)
{
	size_t prefix_len = 0;
	if (!candidate_prefix_len(target_path, &prefix_len))
		return (size_t)-1;
	uint64_t pid = (uint64_t)GetCurrentProcessId();
	return prefix_len + decimal_digits(pid) + decimal_digits(attempt) + 11;
}

int fun_test_ini_write_candidate_path(const char *target_path, unsigned attempt,
									  char *out, size_t out_size)
{
	size_t prefix_len = 0;
	if (!out || !candidate_prefix_len(target_path, &prefix_len))
		return 0;
	uint64_t pid = (uint64_t)GetCurrentProcessId();
	if (prefix_len >= out_size || prefix_len >= 1024)
		return 0;
	char prefix[1024];
	fun_memory_copy((Memory)target_path, (Memory)prefix, prefix_len);
	prefix[prefix_len] = '\0';
	char pid_text[32];
	char attempt_text[32];
	char part1[1024];
	char part2[1024];
	char part3[1024];
	char part4[1024];
	if (fun_error_is_error(
			fun_string_from_int((int64_t)pid, 10, pid_text, sizeof(pid_text))
				.error) ||
		fun_error_is_error(fun_string_from_int((int64_t)attempt, 10,
											   attempt_text,
											   sizeof(attempt_text))
							   .error))
		return 0;
	if (!seam_join(part1, sizeof(part1), prefix, ".funi-") ||
		!seam_join(part2, sizeof(part2), part1, pid_text) ||
		!seam_join(part3, sizeof(part3), part2, "-") ||
		!seam_join(part4, sizeof(part4), part3, attempt_text) ||
		!seam_join(out, out_size, part4, ".tmp"))
		return 0;
	return fun_string_length(out) ==
		   fun_test_ini_write_candidate_len(target_path, attempt);
}
