/* bignumber module tests */
#include "fundamental/bignumber/bignumber.h"
#include "fundamental/console/console.h"

#define NL 8
#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

static int g_failures;

static void expect(int cond, const char *name)
{
	if (cond) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
	} else {
		fun_console_write("FAIL: ");
		fun_console_write_line(name);
		g_failures++;
	}
}

static BigNumber make_p256(void)
{
	static const uint8_t p[32] = { 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00,
								   0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
								   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF,
								   0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
								   0xFF, 0xFF, 0xFF, 0xFF };
	return fun_bignumber_from_bytes(NL, p);
}

#define NL384 12

static BigNumber make_p384(void)
{
	/* secp384r1 prime: 28x FF, FFFFFFFE, FFFFFFFF, 8x 00, FFFFFFFF */
	static const uint8_t p[48] = {
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF
	};
	return fun_bignumber_from_bytes(NL384, p);
}

static BigNumber make_n384(void)
{
	/* secp384r1 group order: 24x FF, then six fixed words */
	static const uint8_t n[48] = {
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0xC7, 0x63, 0x4D, 0x81, 0xF4, 0x37, 0x2D, 0xDF, 0x58, 0x1A, 0x0D, 0xB2,
		0x48, 0xB0, 0xA7, 0x7A, 0xEC, 0xEC, 0x19, 0x6A, 0xCC, 0xC5, 0x29, 0x73
	};
	return fun_bignumber_from_bytes(NL384, n);
}

/* Simple deterministic LCG for reproducible pseudo-random operands. */
static uint32_t lcg_state = 0x12345678u;

static uint32_t lcg_next(void)
{
	lcg_state = lcg_state * 1664525u + 1013904223u;
	return lcg_state;
}

static BigNumber make_random(uint32_t limbs)
{
	BigNumber r = fun_bignumber_zero(limbs);
	uint32_t i;

	for (i = 0; i < limbs; i++)
		r.d[i] = lcg_next();
	return r;
}

/*
 * Independent reduction oracle: computes prod mod modulus with public
 * bignumber operations only (shift, add, compare, subtract), one bit at
 * a time, MSB first. Slow but independent of the fast reduction paths.
 */
static BigNumber oracle_reduce(const uint64_t *prod, const BigNumber *modulus)
{
	uint32_t n = modulus->limbs;
	int total_bits = (int)(n * 2 * 32);
	BigNumber r = fun_bignumber_zero(n);
	BigNumber two = fun_bignumber_from_u32(n, 2);
	int b;

	for (b = total_bits - 1; b >= 0; b--) {
		uint32_t in_bit = (uint32_t)((prod[b / 32] >> (b % 32)) & 1);
		BigNumber bit = fun_bignumber_from_u32(n, in_bit);

		r = fun_bignumber_modular_add(&r, &r, modulus);
		r = fun_bignumber_modular_add(&r, &bit, modulus);
	}
	(void)two;
	return r;
}

static int modmul_matches_oracle(const BigNumber *a, const BigNumber *b,
								 const BigNumber *modulus)
{
	uint64_t prod[2 * BIGNUMBER_MAX_LIMBS];
	BigNumber fast, slow;
	size_t i;

	for (i = 0; i < 2 * BIGNUMBER_MAX_LIMBS; i++)
		prod[i] = 0;
	fun_bignumber_multiply_wide(prod, a, b);

	fast = fun_bignumber_modular_multiply(a, b, modulus);
	slow = oracle_reduce(prod, modulus);
	return fun_bignumber_compare(&fast, &slow) == 0;
}

static void test_modmul_p384_against_oracle(void)
{
	BigNumber p = make_p384();
	BigNumber one = fun_bignumber_from_u32(NL384, 1);
	BigNumber two = fun_bignumber_from_u32(NL384, 2);
	BigNumber zero = fun_bignumber_zero(NL384);
	BigNumber pm1 = fun_bignumber_subtract(&p, &one);
	BigNumber pm2 = fun_bignumber_subtract(&p, &two);
	static const uint8_t all_ff[48] = {
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
	};
	BigNumber ff = fun_bignumber_from_bytes(NL384, all_ff);
	BigNumber nearv[5];
	BigNumber smallv[5];
	int round;
	int k;

	for (round = 0; round < 200; round++) {
		BigNumber a = make_random(NL384);
		BigNumber b = make_random(NL384);

		expect(modmul_matches_oracle(&a, &b, &p),
			   "test_modmul_p384_against_oracle");
	}

	/* Adversarial operands: near the modulus, all-ones, and extremes. */
	expect(modmul_matches_oracle(&pm1, &pm1, &p),
		   "test_modmul_p384_against_oracle");
	expect(modmul_matches_oracle(&pm1, &pm2, &p),
		   "test_modmul_p384_against_oracle");
	expect(modmul_matches_oracle(&ff, &ff, &p),
		   "test_modmul_p384_against_oracle");
	expect(modmul_matches_oracle(&ff, &pm1, &p),
		   "test_modmul_p384_against_oracle");
	expect(modmul_matches_oracle(&ff, &one, &p),
		   "test_modmul_p384_against_oracle");
	expect(modmul_matches_oracle(&zero, &pm1, &p),
		   "test_modmul_p384_against_oracle");
	expect(modmul_matches_oracle(&zero, &zero, &p),
		   "test_modmul_p384_against_oracle");
	expect(modmul_matches_oracle(&one, &pm1, &p),
		   "test_modmul_p384_against_oracle");

	/* Values in [p-5, p-1] and [1, 5], each against a random partner. */
	for (k = 0; k < 5; k++) {
		BigNumber small = fun_bignumber_from_u32(NL384, (uint32_t)(k + 1));
		BigNumber partner = make_random(NL384);

		nearv[k] = fun_bignumber_subtract(&p, &small);
		smallv[k] = small;
		expect(modmul_matches_oracle(&nearv[k], &partner, &p),
			   "test_modmul_p384_against_oracle");
		expect(modmul_matches_oracle(&smallv[k], &partner, &p),
			   "test_modmul_p384_against_oracle");
	}

	/* Cross the near-modulus and small ranges. */
	for (k = 0; k < 5; k++) {
		expect(modmul_matches_oracle(&nearv[k], &smallv[4 - k], &p),
			   "test_modmul_p384_against_oracle");
	}
}

static void test_modmul_p384_edge(void)
{
	BigNumber p = make_p384();
	BigNumber one = fun_bignumber_from_u32(NL384, 1);
	BigNumber pm1 = fun_bignumber_subtract(&p, &one);
	BigNumber sq = fun_bignumber_modular_multiply(&pm1, &pm1, &p);
	BigNumber three = fun_bignumber_from_u32(NL384, 3);
	BigNumber five = fun_bignumber_from_u32(NL384, 5);
	BigNumber fifteen = fun_bignumber_from_u32(NL384, 15);
	BigNumber prod = fun_bignumber_modular_multiply(&three, &five, &p);

	expect(fun_bignumber_is_one(&sq), "test_modmul_p384_pm1_squared");
	expect(fun_bignumber_compare(&prod, &fifteen) == 0,
		   "test_modmul_p384_small");
	(void)one;
}

static void test_modinv_p384_random(void)
{
	BigNumber p = make_p384();
	BigNumber n = make_n384();
	int round;

	for (round = 0; round < 32; round++) {
		BigNumber a = make_random(NL384);
		BigNumber a_p, inv, check;

		a_p = fun_bignumber_modular_multiply(&a, &a, &p);
		inv = fun_bignumber_modular_inverse(&a_p, &p);
		check = fun_bignumber_modular_multiply(&a_p, &inv, &p);
		expect(fun_bignumber_is_one(&check), "test_modinv_p384_random_p");
		if (!fun_bignumber_is_one(&check))
			return;

		{
			BigNumber a_n;
			BigNumber inv_n, check_n;
			(void)round;

			a_n = fun_bignumber_modular_multiply(&a, &a, &n);
			if (fun_bignumber_is_zero(&a_n))
				continue;
			inv_n = fun_bignumber_modular_inverse(&a_n, &n);
			check_n = fun_bignumber_modular_multiply(&a_n, &inv_n, &n);
			expect(fun_bignumber_is_one(&check_n), "test_modinv_p384_random_n");
			if (!fun_bignumber_is_one(&check_n))
				return;
		}
	}
}

static void test_modinv_edges(void)
{
	BigNumber p = make_p384();
	BigNumber zero = fun_bignumber_zero(NL384);
	BigNumber one = fun_bignumber_from_u32(NL384, 1);
	BigNumber two = fun_bignumber_from_u32(NL384, 2);
	BigNumber inv;

	inv = fun_bignumber_modular_inverse(&zero, &p);
	expect(fun_bignumber_is_zero(&inv), "test_modinv_zero");

	inv = fun_bignumber_modular_inverse(&one, &p);
	expect(fun_bignumber_is_one(&inv), "test_modinv_one");

	/* a == modulus reduces to zero, so there is no inverse. */
	inv = fun_bignumber_modular_inverse(&p, &p);
	expect(fun_bignumber_is_zero(&inv), "test_modinv_modulus");

	inv = fun_bignumber_modular_inverse(&two, &p);
	{
		BigNumber check = fun_bignumber_modular_multiply(&two, &inv, &p);
		expect(fun_bignumber_is_one(&check), "test_modinv_two");
	}
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	BigNumber p = make_p256();
	BigNumber e8 = fun_bignumber_from_u32(NL, 8);
	BigNumber e2 = fun_bignumber_from_u32(NL, 2);
	BigNumber one = fun_bignumber_from_u32(NL, 1);
	BigNumber three = fun_bignumber_from_u32(NL, 3);
	BigNumber a = fun_bignumber_from_u32(NL, 3);
	BigNumber b = fun_bignumber_from_u32(NL, 5);

	/* basic arithmetic */
	{
		BigNumber s = fun_bignumber_add(&a, &b);
		BigNumber d = fun_bignumber_subtract(&b, &a);
		expect(fun_bignumber_compare(&s, &e8) == 0, "test_add");
		expect(fun_bignumber_compare(&d, &e2) == 0, "test_sub");
	}

	{
		BigNumber z = fun_bignumber_zero(NL);
		BigNumber two = fun_bignumber_from_u32(NL, 2);
		expect(fun_bignumber_is_zero(&z) && !fun_bignumber_is_zero(&one),
			   "test_is_zero");
		expect(fun_bignumber_is_one(&one) && !fun_bignumber_is_one(&two),
			   "test_is_one");
	}

	/* modular add */
	{
		BigNumber s = fun_bignumber_modular_add(&a, &b, &p);
		expect(fun_bignumber_compare(&s, &e8) == 0, "test_modadd_basic");
	}
	{
		BigNumber pm1 = fun_bignumber_subtract(&p, &one);
		BigNumber s = fun_bignumber_modular_add(&pm1, &e2, &p);
		expect(fun_bignumber_compare(&s, &one) == 0, "test_modadd_wrap");
	}

	/* modular sub */
	{
		BigNumber s = fun_bignumber_modular_subtract(&b, &a, &p);
		expect(fun_bignumber_compare(&s, &e2) == 0, "test_modsub_basic");
	}
	{
		BigNumber expected = fun_bignumber_subtract(&p, &three);
		BigNumber r = fun_bignumber_modular_subtract(&e2, &b, &p);
		expect(fun_bignumber_compare(&r, &expected) == 0, "test_modsub_wrap");
	}

	/* modular multiply */
	{
		BigNumber p15 = fun_bignumber_from_u32(NL, 15);
		BigNumber prod = fun_bignumber_modular_multiply(&a, &b, &p);
		expect(fun_bignumber_compare(&prod, &p15) == 0, "test_modmul_small");
	}
	{
		BigNumber pm1 = fun_bignumber_subtract(&p, &one);
		BigNumber pm2 = fun_bignumber_subtract(&p, &e2);
		BigNumber prod = fun_bignumber_modular_multiply(&pm1, &e2, &p);
		expect(fun_bignumber_compare(&prod, &pm2) == 0,
			   "test_modmul_pm1_times_2");
	}
	{
		BigNumber pm1 = fun_bignumber_subtract(&p, &one);
		BigNumber sq = fun_bignumber_modular_multiply(&pm1, &pm1, &p);
		expect(fun_bignumber_compare(&sq, &one) == 0,
			   "test_modmul_pm1_squared");
	}

	/* modular inverse */
	{
		BigNumber inv = fun_bignumber_modular_inverse(&a, &p);
		BigNumber check = fun_bignumber_modular_multiply(&a, &inv, &p);
		expect(fun_bignumber_is_one(&check), "test_modinv_3");
	}
	{
		BigNumber pm1 = fun_bignumber_subtract(&p, &one);
		BigNumber inv = fun_bignumber_modular_inverse(&pm1, &p);
		expect(fun_bignumber_compare(&inv, &pm1) == 0, "test_modinv_pm1");
	}

	test_modmul_p384_against_oracle();
	test_modmul_p384_edge();
	test_modinv_p384_random();
	test_modinv_edges();

	fun_console_flush();
	return g_failures ? 1 : 0;
}