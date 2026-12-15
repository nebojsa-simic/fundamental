#ifndef FILE_FIXTURE_H
#define FILE_FIXTURE_H

#include <stdbool.h>

/*
 * Test-only file fixtures.
 *
 * A suite that needs a file it cannot check in - a scratch lock target, for
 * example - creates it through this seam before the first case that uses it
 * and removes it once no case needs it. The implementation is a
 * per-platform unit (tests/file_fixture_<platform>.c) selected by the test
 * build scripts; it is not part of the vendored library. Shared test code
 * calls only these two functions, so it contains no platform include, no
 * file-descriptor type and no create or delete call of its own.
 */

/*
 * Create the file at path when it is absent. An existing file is opened and
 * left untouched, never truncated. Returns true on success.
 */
bool test_fixture_create(const char *path);

/*
 * Best-effort delete of path. Returns true when the path is gone afterwards,
 * including when it was already gone, so the step is idempotent.
 */
bool test_fixture_remove(const char *path);

#endif /* FILE_FIXTURE_H */