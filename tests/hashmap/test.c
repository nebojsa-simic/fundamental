#include "fundamental/hashmap/hashmap.h"
#include "fundamental/console/console.h"

DEFINE_HASHMAP_TYPE(int, int)

/* Custom key type: exercises the DEFINE_HASHMAP_TYPE_CUSTOM family. */
typedef struct {
	int x;
	int y;
} Point;

static uint64_t fun_hash_Point(const void *key)
{
	const Point *p = (const Point *)key;
	return fun_hash_int(&p->x) ^ (fun_hash_int(&p->y) << 1);
}

static bool fun_equals_Point(const void *k1, const void *k2)
{
	const Point *p1 = (const Point *)k1;
	const Point *p2 = (const Point *)k2;
	return p1->x == p2->x && p1->y == p2->y;
}

DEFINE_HASHMAP_TYPE_CUSTOM(Point, int, fun_hash_Point, fun_equals_Point)

/* Compile-only instantiation: the string-key family must generate the
 * first-wins helper as well. Nothing here is called at run time, because that
 * family's hash/equals behaviour is out of scope for this change. */
DEFINE_HASHMAP_STRING_KEY(int)

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

static int g_failures = 0;

/* Reports one assertion: green check on success, FAIL line plus a failure count
 * otherwise. Returns cond so callers can keep their early-exit structure. */
static int expect(int cond, const char *name)
{
	if (cond) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
		return 1;
	}

	fun_console_write("FAIL: ");
	fun_console_write_line(name);
	g_failures++;
	return 0;
}

static void test_generic_hash_int(void)
{
	int value = 42;
	int same = 42;
	int other = 99;

	if (!expect(fun_hash_int(&value) == 42, "fun_hash_int"))
		return;
	if (!expect(fun_equals_int(&value, &same), "fun_equals_int equal"))
		return;
	if (!expect(!fun_equals_int(&value, &other), "fun_equals_int different"))
		return;
}

static void test_generic_hash_string(void)
{
	char *str1 = "hello";
	char *str2 = "hello";
	char *str3 = "world";

	if (!expect(fun_hash_string(str1) == fun_hash_string(str2),
				"fun_hash_string"))
		return;
	if (!expect(fun_equals_string(str1, str2), "fun_equals_string equal"))
		return;
	if (!expect(!fun_equals_string(str1, str3), "fun_equals_string different"))
		return;
}

static void test_generic_hash_ptr(void)
{
	int val = 42;
	int other_val = 99;
	void *ptr1 = &val;
	void *ptr2 = &val;
	void *ptr3 = &other_val;

	if (!expect(fun_hash_ptr(ptr1) == fun_hash_ptr(ptr2), "fun_hash_ptr"))
		return;
	if (!expect(fun_equals_ptr(ptr1, ptr2), "fun_equals_ptr equal"))
		return;
	if (!expect(!fun_equals_ptr(ptr1, ptr3), "fun_equals_ptr different"))
		return;
}

static void test_fun_hashmap_int_int_create(void)
{
	intintHashMapResult result = fun_hashmap_int_int_create(16);
	if (!expect(result.error.code == ERROR_CODE_NO_ERROR, "create: succeeds"))
		return;

	if (!expect(fun_hashmap_int_int_size(&result.value) == 0,
				"create: empty")) {
		(void)fun_hashmap_int_int_destroy(&result.value);
		return;
	}

	(void)expect(fun_hashmap_int_int_destroy(&result.value).code ==
					 ERROR_CODE_NO_ERROR,
				 "create: destroy");
}

static void test_fun_hashmap_int_int_put_get(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"put_get: create"))
		return;

	intintHashMap map = create_result.value;
	int kept = 0;

	if (!expect(fun_hashmap_int_int_put(&map, 1, 100).code ==
					ERROR_CODE_NO_ERROR,
				"put_get: put 1")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_put(&map, 2, 200).code ==
					ERROR_CODE_NO_ERROR,
				"put_get: put 2")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_put(&map, 3, 300).code ==
					ERROR_CODE_NO_ERROR,
				"put_get: put 3")) {
		goto cleanup;
	}

	if (!expect(fun_hashmap_int_int_get(&map, 1) == 100, "put_get: get 1"))
		goto cleanup;
	if (!expect(fun_hashmap_int_int_get(&map, 2) == 200, "put_get: get 2"))
		goto cleanup;
	if (!expect(fun_hashmap_int_int_get(&map, 3) == 300, "put_get: get 3"))
		goto cleanup;

	/* The raw API must agree with the typed wrapper. */
	if (!expect(fun_hashmap_get(&map.map, &(int){ 2 }, &kept).code ==
						ERROR_CODE_NO_ERROR &&
					kept == 200,
				"put_get: raw get")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "put_get: destroy");
}

static void test_fun_hashmap_int_int_update_existing_key(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"update_existing: create"))
		return;

	intintHashMap map = create_result.value;

	if (!expect(fun_hashmap_int_int_put(&map, 1, 100).code ==
					ERROR_CODE_NO_ERROR,
				"update_existing: initial put")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_get(&map, 1) == 100,
				"update_existing: initial value kept")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_put(&map, 1, 999).code ==
					ERROR_CODE_NO_ERROR,
				"update_existing: replace")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_get(&map, 1) == 999,
				"update_existing: new value kept")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_size(&map) == 1,
				"update_existing: count unchanged")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "update_existing: destroy");
}

static void test_fun_hashmap_int_int_get_nonexistent_key(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"get_missing: create"))
		return;

	intintHashMap map = create_result.value;

	if (!expect(fun_hashmap_int_int_put(&map, 1, 100).code ==
					ERROR_CODE_NO_ERROR,
				"get_missing: put")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_get(&map, 1) == 100,
				"get_missing: present key")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_get(&map, 999) == 0,
				"get_missing: typed getter returns zero")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "get_missing: destroy");
}

static void test_fun_hashmap_int_int_contains(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"contains: create"))
		return;

	intintHashMap map = create_result.value;
	bool contains = false;

	if (!expect(fun_hashmap_int_int_put(&map, 42, 4200).code ==
					ERROR_CODE_NO_ERROR,
				"contains: put")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_contains(&map, 42, &contains).code ==
						ERROR_CODE_NO_ERROR &&
					contains,
				"contains: present key")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_contains(&map, 99, &contains).code ==
						ERROR_CODE_NO_ERROR &&
					!contains,
				"contains: absent key")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "contains: destroy");
}

static void test_fun_hashmap_int_int_remove(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"remove: create"))
		return;

	intintHashMap map = create_result.value;

	int all_put = 1;
	for (int i = 1; i <= 3; i++) {
		all_put = all_put && fun_hashmap_int_int_put(&map, i, i * 100).code ==
								 ERROR_CODE_NO_ERROR;
	}
	if (!expect(all_put, "remove: insert three keys"))
		goto cleanup;
	if (!expect(fun_hashmap_int_int_size(&map) == 3, "remove: size 3"))
		goto cleanup;
	if (!expect(fun_hashmap_int_int_remove(&map, 2).code == ERROR_CODE_NO_ERROR,
				"remove: remove 2")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_size(&map) == 2, "remove: size 2"))
		goto cleanup;
	if (!expect(fun_hashmap_int_int_get(&map, 1) == 100,
				"remove: sibling 1 kept")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_get(&map, 3) == 300,
				"remove: sibling 3 kept")) {
		goto cleanup;
	}
	if (!expect(fun_error_is_error(fun_hashmap_int_int_remove(&map, 999)),
				"remove: missing key errors")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "remove: destroy");
}

static void test_fun_hashmap_collision_handling(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(4);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"collision: create"))
		return;

	intintHashMap map = create_result.value;

	int all_put = 1;
	for (int i = 0; i < 20; i++) {
		all_put = all_put && fun_hashmap_int_int_put(&map, i, i * 100).code ==
								 ERROR_CODE_NO_ERROR;
	}
	if (!expect(all_put, "collision: 20 inserts into 4 buckets"))
		goto cleanup;

	int all_read = 1;
	for (int i = 0; i < 20; i++) {
		all_read = all_read && fun_hashmap_int_int_get(&map, i) == i * 100;
	}
	if (!expect(all_read, "collision: every key reads back"))
		goto cleanup;
	if (!expect(fun_hashmap_int_int_size(&map) == 20, "collision: size"))
		goto cleanup;

	/* First-wins must also find a duplicate that is not at a chain head. */
	boolResult duplicate = fun_hashmap_int_int_put_if_absent(&map, 5, 999999);
	if (!expect(duplicate.error.code == ERROR_CODE_NO_ERROR && !duplicate.value,
				"collision: put_if_absent finds chained duplicate")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_get(&map, 5) == 500,
				"collision: chained duplicate keeps first value")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "collision: destroy");
}

static void test_fun_hashmap_int_int_size_queries(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"size_queries: create"))
		return;

	intintHashMap map = create_result.value;

	if (!expect(fun_hashmap_int_int_size(&map) == 0, "size_queries: empty"))
		goto cleanup;
	if (!expect(fun_hashmap_int_int_put(&map, 1, 100).code ==
						ERROR_CODE_NO_ERROR &&
					fun_hashmap_int_int_size(&map) == 1,
				"size_queries: 1")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_put(&map, 2, 200).code ==
						ERROR_CODE_NO_ERROR &&
					fun_hashmap_int_int_size(&map) == 2,
				"size_queries: 2")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_remove(&map, 1).code ==
						ERROR_CODE_NO_ERROR &&
					fun_hashmap_int_int_size(&map) == 1,
				"size_queries: after remove")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "size_queries: destroy");
}

static void test_fun_hashmap_memory_leak_prevention(void)
{
	for (int i = 0; i < 10; i++) {
		intintHashMapResult result = fun_hashmap_int_int_create(8);
		if (!expect(result.error.code == ERROR_CODE_NO_ERROR, "leak: create"))
			return;

		int all_put = 1;
		for (int j = 0; j < 5; j++) {
			all_put = all_put &&
					  fun_hashmap_int_int_put(&result.value, j, j * 10).code ==
						  ERROR_CODE_NO_ERROR;
		}

		int destroyed = fun_hashmap_int_int_destroy(&result.value).code ==
						ERROR_CODE_NO_ERROR;
		if (!expect(all_put && destroyed, "leak: create, fill and destroy"))
			return;
	}
}

static bool hashmap_sum_visitor(const void *key, const void *value,
								void *context)
{
	(void)value;
	int *sum = (int *)context;
	*sum += *(const int *)key;
	return true;
}

static bool hashmap_stop_visitor(const void *key, const void *value,
								 void *context)
{
	(void)key;
	(void)value;
	int *count = (int *)context;
	(*count)++;
	return false;
}

/* Stops on the last of three entries (map order is unspecified). */
static bool hashmap_stop_last_visitor(const void *key, const void *value,
									  void *context)
{
	(void)key;
	(void)value;
	int *count = (int *)context;
	(*count)++;
	return *count < 3;
}

static int g_null_context_calls = 0;

static bool hashmap_null_context_visitor(const void *key, const void *value,
										 void *context)
{
	(void)key;
	(void)value;
	if (context == NULL)
		g_null_context_calls++;
	return false;
}

static void test_fun_hashmap_for_each(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"for_each: create"))
		return;
	intintHashMap map = create_result.value;

	if (!expect(fun_hashmap_int_int_put(&map, 1, 10).code ==
						ERROR_CODE_NO_ERROR &&
					fun_hashmap_int_int_put(&map, 2, 20).code ==
						ERROR_CODE_NO_ERROR &&
					fun_hashmap_int_int_put(&map, 3, 30).code ==
						ERROR_CODE_NO_ERROR,
				"for_each: put")) {
		goto cleanup;
	}

	int sum = 0;
	if (!expect(fun_hashmap_for_each(&map.map, hashmap_sum_visitor, &sum).code ==
						ERROR_CODE_NO_ERROR &&
					sum == 6,
				"for_each: full traversal")) {
		goto cleanup;
	}

	int visited = 0;
	if (!expect(fun_hashmap_for_each(&map.map, hashmap_stop_visitor, &visited)
							.code == ERROR_CODE_NO_ERROR &&
					visited == 1,
				"for_each: early stop")) {
		goto cleanup;
	}

	g_null_context_calls = 0;
	if (!expect(fun_hashmap_for_each(&map.map, hashmap_null_context_visitor,
									 NULL)
							.code == ERROR_CODE_NO_ERROR &&
					g_null_context_calls == 1,
				"for_each: NULL context")) {
		goto cleanup;
	}

	/* Stopping on the last entry is still a successful walk. */
	int stopped_last = 0;
	if (!expect(fun_hashmap_for_each(&map.map, hashmap_stop_last_visitor,
									 &stopped_last)
							.code == ERROR_CODE_NO_ERROR &&
					stopped_last == 3,
				"for_each: stop on last entry")) {
		goto cleanup;
	}

	if (!expect(fun_hashmap_for_each(NULL, hashmap_sum_visitor, &sum).code ==
					ERROR_CODE_NULL_POINTER,
				"for_each: NULL map")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_for_each(&map.map, NULL, NULL).code ==
					ERROR_CODE_NULL_POINTER,
				"for_each: NULL callback")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "for_each: destroy");
}

static void test_fun_hashmap_put_if_absent(void)
{
	HashMapResult create_result = fun_hashmap_create(
		sizeof(int), sizeof(int), 16, fun_hash_int, fun_equals_int);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"put_if_absent: create"))
		return;

	HashMap map = create_result.value;
	int key = 7;
	int first = 100;
	int second = 999;
	int read_back = 0;
	bool contains = true;

	boolResult inserted = fun_hashmap_put_if_absent(&map, &key, &first);
	if (!expect(inserted.error.code == ERROR_CODE_NO_ERROR && inserted.value,
				"put_if_absent: absent key inserts")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_size(&map) == 1, "put_if_absent: size 1"))
		goto cleanup;
	if (!expect(fun_hashmap_get(&map, &key, &read_back).code ==
						ERROR_CODE_NO_ERROR &&
					read_back == 100,
				"put_if_absent: inserted value readable")) {
		goto cleanup;
	}

	boolResult duplicate = fun_hashmap_put_if_absent(&map, &key, &second);
	if (!expect(duplicate.error.code == ERROR_CODE_NO_ERROR && !duplicate.value,
				"put_if_absent: duplicate reports false")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_size(&map) == 1, "put_if_absent: size still 1")) {
		goto cleanup;
	}
	read_back = 0;
	if (!expect(fun_hashmap_get(&map, &key, &read_back).code ==
						ERROR_CODE_NO_ERROR &&
					read_back == 100,
				"put_if_absent: first value kept")) {
		goto cleanup;
	}

	boolResult null_map = fun_hashmap_put_if_absent(NULL, &key, &first);
	if (!expect(null_map.error.code == ERROR_CODE_NULL_POINTER &&
					!null_map.value,
				"put_if_absent: NULL map")) {
		goto cleanup;
	}
	boolResult null_key = fun_hashmap_put_if_absent(&map, NULL, &first);
	if (!expect(null_key.error.code == ERROR_CODE_NULL_POINTER &&
					!null_key.value,
				"put_if_absent: NULL key")) {
		goto cleanup;
	}
	boolResult null_value = fun_hashmap_put_if_absent(&map, &key, NULL);
	if (!expect(null_value.error.code == ERROR_CODE_NULL_POINTER &&
					!null_value.value,
				"put_if_absent: NULL value")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_contains(&map, &key, &contains).code ==
						ERROR_CODE_NO_ERROR &&
					contains,
				"put_if_absent: map intact after NULL arguments")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "put_if_absent: destroy");
}

/* A map-wide key_size/value_size of SIZE_MAX / 2 makes the corresponding
 * allocation fail deterministically on every supported platform, which is the
 * only way to reach the unwind path without an allocator hook. */
static void test_fun_hashmap_put_if_absent_value_allocation_failure(void)
{
	HashMapResult create_result = fun_hashmap_create(
		sizeof(int), (size_t)-1 / 2, 16, fun_hash_int, fun_equals_int);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"alloc_fail_value: create"))
		return;

	HashMap map = create_result.value;
	int key = 5;
	int value = 50;
	bool contains = true;

	/* Precondition: if an allocator ever accepted this size, the insert would
	 * copy it instead of failing, so fail with a message rather than a fault. */
	MemoryResult probe = fun_memory_allocate(map.value_size);
	if (!expect(fun_error_is_error(probe.error),
				"alloc_fail_value: allocator refuses the size"))
		goto cleanup;

	boolResult result = fun_hashmap_put_if_absent(&map, &key, &value);
	if (!expect(result.error.code == ERROR_CODE_HASHMAP_FULL && !result.value,
				"alloc_fail_value: reports HASHMAP_FULL")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_size(&map) == 0,
				"alloc_fail_value: count unchanged")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_contains(&map, &key, &contains).code ==
						ERROR_CODE_NO_ERROR &&
					!contains,
				"alloc_fail_value: key still absent")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "alloc_fail_value: destroy");
}

static void test_fun_hashmap_put_if_absent_key_allocation_failure(void)
{
	HashMapResult create_result = fun_hashmap_create(
		(size_t)-1 / 2, sizeof(int), 16, fun_hash_int, fun_equals_int);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"alloc_fail_key: create"))
		return;

	HashMap map = create_result.value;
	int key = 6;
	int value = 60;
	bool contains = true;

	MemoryResult probe = fun_memory_allocate(map.key_size);
	if (!expect(fun_error_is_error(probe.error),
				"alloc_fail_key: allocator refuses the size"))
		goto cleanup;

	boolResult result = fun_hashmap_put_if_absent(&map, &key, &value);
	if (!expect(result.error.code == ERROR_CODE_HASHMAP_FULL && !result.value,
				"alloc_fail_key: reports HASHMAP_FULL")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_size(&map) == 0,
				"alloc_fail_key: count unchanged")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_contains(&map, &key, &contains).code ==
						ERROR_CODE_NO_ERROR &&
					!contains,
				"alloc_fail_key: key still absent")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "alloc_fail_key: destroy");
}

static void test_fun_hashmap_put_if_absent_typed(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"put_if_absent_typed: create"))
		return;

	intintHashMap map = create_result.value;

	boolResult inserted = fun_hashmap_int_int_put_if_absent(&map, 3, 30);
	if (!expect(inserted.error.code == ERROR_CODE_NO_ERROR && inserted.value,
				"put_if_absent_typed: first insert")) {
		goto cleanup;
	}
	boolResult duplicate = fun_hashmap_int_int_put_if_absent(&map, 3, 99);
	if (!expect(duplicate.error.code == ERROR_CODE_NO_ERROR && !duplicate.value,
				"put_if_absent_typed: duplicate reports false")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_get(&map, 3) == 30,
				"put_if_absent_typed: first value kept")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_int_int_size(&map) == 1,
				"put_if_absent_typed: count unchanged")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "put_if_absent_typed: destroy");
}

static void test_fun_hashmap_put_if_absent_custom_key(void)
{
	PointintHashMapResult create_result = fun_hashmap_Point_int_create(16);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"put_if_absent_custom: create"))
		return;

	PointintHashMap map = create_result.value;
	Point p1 = { 1, 2 };
	Point p2 = { 1, 2 };
	Point p3 = { 3, 4 };

	boolResult inserted = fun_hashmap_Point_int_put_if_absent(&map, p1, 10);
	if (!expect(inserted.error.code == ERROR_CODE_NO_ERROR && inserted.value,
				"put_if_absent_custom: insert p1")) {
		goto cleanup;
	}
	boolResult duplicate = fun_hashmap_Point_int_put_if_absent(&map, p2, 20);
	if (!expect(duplicate.error.code == ERROR_CODE_NO_ERROR && !duplicate.value,
				"put_if_absent_custom: equal coordinates are duplicates")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_Point_int_put_if_absent(&map, p3, 30).value,
				"put_if_absent_custom: insert p3")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_Point_int_get(&map, p1) == 10,
				"put_if_absent_custom: first value kept")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_Point_int_size(&map) == 2,
				"put_if_absent_custom: size 2")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_Point_int_destroy(&map).code ==
					 ERROR_CODE_NO_ERROR,
				 "put_if_absent_custom: destroy");
}

static void test_fun_hashmap_put_if_absent_pointer_value(void)
{
	static int target_a = 1;
	static int target_b = 2;
	void *first = &target_a;
	void *second = &target_b;
	void *stored = NULL;

	HashMapResult create_result = fun_hashmap_create(
		sizeof(int), sizeof(void *), 16, fun_hash_int, fun_equals_int);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"put_if_absent_pointer: create"))
		return;

	HashMap map = create_result.value;
	int key = 1;

	boolResult inserted = fun_hashmap_put_if_absent(&map, &key, &first);
	if (!expect(inserted.error.code == ERROR_CODE_NO_ERROR && inserted.value,
				"put_if_absent_pointer: insert")) {
		goto cleanup;
	}
	boolResult duplicate = fun_hashmap_put_if_absent(&map, &key, &second);
	if (!expect(duplicate.error.code == ERROR_CODE_NO_ERROR && !duplicate.value,
				"put_if_absent_pointer: duplicate reports false")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_get(&map, &key, &stored).code ==
						ERROR_CODE_NO_ERROR &&
					stored == first,
				"put_if_absent_pointer: original pointer kept")) {
		goto cleanup;
	}
	if (!expect(fun_hashmap_size(&map) == 1, "put_if_absent_pointer: size 1")) {
		goto cleanup;
	}

cleanup:
	(void)expect(fun_hashmap_destroy(&map).code == ERROR_CODE_NO_ERROR,
				 "put_if_absent_pointer: destroy");
}

static void test_fun_hashmap_destroyed_map(void)
{
	intintHashMapResult create_result = fun_hashmap_int_int_create(4);
	if (!expect(create_result.error.code == ERROR_CODE_NO_ERROR,
				"destroyed: create"))
		return;

	intintHashMap map = create_result.value;
	int key = 1;
	int value = 10;

	if (!expect(fun_hashmap_int_int_destroy(&map).code == ERROR_CODE_NO_ERROR,
				"destroyed: destroy")) {
		return;
	}

	if (!expect(fun_hashmap_put(&map.map, &key, &value).code ==
					ERROR_CODE_HASHMAP_DESTROYED,
				"destroyed: put rejected")) {
		return;
	}

	boolResult inserted = fun_hashmap_put_if_absent(&map.map, &key, &value);
	if (!expect(inserted.error.code == ERROR_CODE_HASHMAP_DESTROYED &&
					!inserted.value,
				"destroyed: put_if_absent rejected")) {
		return;
	}

	int out_value = 1234;
	if (!expect(fun_hashmap_get(&map.map, &key, &out_value).code ==
						ERROR_CODE_HASHMAP_DESTROYED &&
					out_value == 1234,
				"destroyed: get rejected, out value untouched")) {
		return;
	}

	bool out_contains = true;
	if (!expect(fun_hashmap_contains(&map.map, &key, &out_contains).code ==
						ERROR_CODE_HASHMAP_DESTROYED &&
					out_contains,
				"destroyed: contains rejected, out flag untouched")) {
		return;
	}

	if (!expect(fun_hashmap_remove(&map.map, &key).code ==
					ERROR_CODE_HASHMAP_DESTROYED,
				"destroyed: remove rejected")) {
		return;
	}

	if (!expect(fun_hashmap_size(&map.map) == 0, "destroyed: size 0"))
		return;

	int visited = 0;
	if (!expect(fun_hashmap_for_each(&map.map, hashmap_stop_visitor, &visited)
							.code == ERROR_CODE_NO_ERROR &&
					visited == 0,
				"destroyed: walk visits nothing")) {
		return;
	}

	if (!expect(fun_hashmap_int_int_get(&map, key) == 0,
				"destroyed: typed getter returns zero"))
		return;
}

static void test_fun_hashmap_zero_initialised_map(void)
{
	HashMap zero_map = { 0 };
	int key = 1;
	int value = 10;

	if (!expect(fun_hashmap_put(&zero_map, &key, &value).code ==
					ERROR_CODE_HASHMAP_DESTROYED,
				"zero_map: put rejected")) {
		return;
	}
	if (!expect(fun_hashmap_put_if_absent(&zero_map, &key, &value).error.code ==
					ERROR_CODE_HASHMAP_DESTROYED,
				"zero_map: put_if_absent rejected")) {
		return;
	}

	int out_value = 4321;
	if (!expect(fun_hashmap_get(&zero_map, &key, &out_value).code ==
						ERROR_CODE_HASHMAP_DESTROYED &&
					out_value == 4321,
				"zero_map: get rejected, out value untouched")) {
		return;
	}

	bool out_contains = false;
	if (!expect(fun_hashmap_contains(&zero_map, &key, &out_contains).code ==
						ERROR_CODE_HASHMAP_DESTROYED &&
					!out_contains,
				"zero_map: contains rejected, out flag untouched")) {
		return;
	}

	if (!expect(fun_hashmap_remove(&zero_map, &key).code ==
					ERROR_CODE_HASHMAP_DESTROYED,
				"zero_map: remove rejected")) {
		return;
	}

	int visited = 0;
	if (!expect(fun_hashmap_for_each(&zero_map, hashmap_stop_visitor, &visited)
							.code == ERROR_CODE_NO_ERROR &&
					visited == 0,
				"zero_map: walk visits nothing")) {
		return;
	}

	if (!expect(fun_hashmap_destroy(&zero_map).code == ERROR_CODE_NO_ERROR,
				"zero_map: destroy is safe")) {
		return;
	}
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running HashMap Module Unit Tests");
	fun_console_write_line("=================================");
	fun_console_write_line("");

	test_generic_hash_int();
	test_generic_hash_string();
	test_generic_hash_ptr();
	test_fun_hashmap_int_int_create();
	test_fun_hashmap_int_int_put_get();
	test_fun_hashmap_int_int_update_existing_key();
	test_fun_hashmap_int_int_get_nonexistent_key();
	test_fun_hashmap_int_int_contains();
	test_fun_hashmap_int_int_remove();
	test_fun_hashmap_collision_handling();
	test_fun_hashmap_int_int_size_queries();
	test_fun_hashmap_memory_leak_prevention();
	test_fun_hashmap_for_each();
	test_fun_hashmap_put_if_absent();
	test_fun_hashmap_put_if_absent_value_allocation_failure();
	test_fun_hashmap_put_if_absent_key_allocation_failure();
	test_fun_hashmap_put_if_absent_typed();
	test_fun_hashmap_put_if_absent_custom_key();
	test_fun_hashmap_put_if_absent_pointer_value();
	test_fun_hashmap_destroyed_map();
	test_fun_hashmap_zero_initialised_map();

	fun_console_write_line("");
	fun_console_write_line("=================================");
	if (g_failures) {
		fun_console_write_line("HashMap tests reported failures");
	} else {
		fun_console_write_line("All hashmap tests completed");
	}
	fun_console_flush();
	return g_failures ? 1 : 0;
}
