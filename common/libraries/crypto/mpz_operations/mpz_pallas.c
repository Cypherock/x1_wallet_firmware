/**
 * @file    mpz_pallas.c
 * @author  Cypherock X1 Team
 * @brief   Pallas curve arithmetic and hash-to-curve (Zcash Orchard)
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2025 by HODL TECH PTE LTD
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject
 * to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR
 * ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 *
 * "Commons Clause" License Condition v1.0
 *
 * The Software is provided to you by the Licensor under the License,
 * as defined below, subject to the following condition.
 *
 * Without limiting other conditions in the License, the grant of
 * rights under the License will not include, and the License does not
 * grant to you, the right to Sell the Software.
 *
 * For purposes of the foregoing, "Sell" means practicing any or all
 * of the rights granted to you under the License to provide to third
 * parties, for a fee or other consideration (including without
 * limitation fees for hosting or consulting/ support services related
 * to the Software), a product or service whose value derives, entirely
 * or substantially, from the functionality of the Software. Any license
 * notice or attribution required by the License must also include
 * this Commons Clause License Condition notice.
 *
 * Software: All X1Wallet associated files.
 * License: MIT
 * Licensor: HODL TECH PTE LTD
 *
 ******************************************************************************
 */

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include "mpz_pallas.h"

#include <string.h>

#include "blake2b.h"
#include "memzero.h"
#include "mpz_pallas_constants.h"

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

#define SIZE_HEX 16
#define LIMBS PALLAS_LIMBS
#define PALLAS_ISOGENY_COUNT 13
// p - 1 = 2^32 * t with t odd
#define PALLAS_TWO_ADICITY 32
// expand_message_xmd output length: two 64-byte field element inputs
#define PALLAS_HASH_TO_FIELD_CHUNK 64
#define PALLAS_HASH_TO_FIELD_BLOCK 128
// DST = D || "-" || curveName || "_XMD:BLAKE2b_SSWU_RO_": Zcash Protocol
// Spec v2026.9.1 [NU7], section 5.4.9.8, p.117
#define PALLAS_HASH_TO_CURVE_ID "pallas"
#define PALLAS_HASH_TO_CURVE_SUITE "_XMD:BLAKE2b_SSWU_RO_"

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

// base field element in Montgomery form (x * 2^256 mod p), little-endian limbs
typedef mp_limb_t fe_t[LIMBS];

typedef struct {
  mpz_t p;                // base field prime
  mpz_t q;                // order of the Pallas group (scalar field prime)
  mpz_t t_half;           // (t - 1) / 2 where p - 1 = 2^32 * t
  fe_t prime;             // p as plain limbs
  mp_limb_t prime_inv;    // -p^-1 mod 2^GMP_LIMB_BITS
  fe_t r2;                // 2^512 mod p as plain limbs
  fe_t one;
  fe_t zero;
  fe_t pallas_b;
  fe_t iso_a;
  fe_t iso_b;
  fe_t z;        // SSWU constant Z = -13
  fe_t theta;    // SSWU constant sqrt(Z / ROOT_OF_UNITY)
  fe_t c6;       // ROOT_OF_UNITY^t, as RFC 9380 sqrt_ratio with Z = ROOT
  fe_t c7;       // ROOT_OF_UNITY^((t + 1) / 2)
  // ROOT_OF_UNITY^(2^k), the Tonelli-Shanks factors without repeated squaring
  fe_t root_pow[PALLAS_TWO_ADICITY + 1];
  fe_t iso[PALLAS_ISOGENY_COUNT];
} pallas_constants_t;

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Copies a field element.
 */
static void fe_copy(fe_t out, const fe_t in);

/**
 * @brief Sets out = in - p if in (with the carry limb) is not below p.
 */
static void fe_reduce_once(fe_t out, const mp_limb_t *in, mp_limb_t carry);

/**
 * @brief Montgomery multiplication out = a * b / 2^256 mod p; out may alias.
 */
static void fe_mul(fe_t out, const fe_t a, const fe_t b);

/**
 * @brief Modular addition out = a + b; out may alias.
 */
static void fe_add(fe_t out, const fe_t a, const fe_t b);

/**
 * @brief Modular subtraction out = a - b; out may alias.
 */
static void fe_sub(fe_t out, const fe_t a, const fe_t b);

/**
 * @brief Returns true if a == b.
 */
static bool fe_equal(const fe_t a, const fe_t b);

/**
 * @brief Converts a reduced integer into Montgomery form.
 */
static void fe_from_mpz(fe_t out, const mpz_t in);

/**
 * @brief Converts out of Montgomery form into a reduced integer.
 */
static void fe_to_mpz(mpz_t out, const fe_t in);

/**
 * @brief Returns the parity of the canonical value of a.
 */
static bool fe_is_odd(const fe_t a);

/**
 * @brief out = base^exponent, square and multiply; out may alias base.
 */
static void fe_pow(fe_t out, const fe_t base, const mpz_t exponent);

/**
 * @brief Modular inverse via mpz_invert; a must not be zero.
 */
static void fe_invert(fe_t out, const fe_t a);

/**
 * @brief Returns sqrt(num/div) if it is a square, else sqrt(ROOT * num/div),
 * as pasta_curves sqrt_ratio. Uses RFC 9380 F.2.1.1 without inversion and a
 * variable time Tonelli-Shanks search.
 * @return bool Indicating if num/div is a square (0 counts as a square)
 */
static bool fe_sqrt_ratio(fe_t out, const fe_t num, const fe_t div);

/**
 * @brief Jacobian doubling p = 2p on y^2 = x^3 + a x + b.
 */
static void jacobian_double(const fe_t a, pallas_jacobian_t *p);

/**
 * @brief Jacobian addition q = p + q, including the identity, doubling and
 * inverse cases (add-2007-bl, dbl-2007-bl).
 */
static void jacobian_add(const fe_t a,
                         const pallas_jacobian_t *p,
                         pallas_jacobian_t *q);

/**
 * @brief pasta_curves hash_to_field: two uniform base field elements.
 */
static void hash_to_field(const char *domain,
                          const uint8_t *msg,
                          size_t msg_len,
                          mpz_t u0,
                          mpz_t u1);

/**
 * @brief Simplified SWU map of a field element onto iso-Pallas, Jacobian
 * output as pasta_curves map_to_curve_simple_swu.
 */
static void map_to_curve_simple_swu(const mpz_t u_int,
                                    pallas_jacobian_t *point);

/**
 * @brief Maps an iso-Pallas point onto Pallas with the 3-isogeny, in Jacobian
 * coordinates as pasta_curves iso_map.
 */
static void iso_map(const pallas_jacobian_t *in, pallas_jacobian_t *out);

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

static pallas_constants_t constants;

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

static void fe_copy(fe_t out, const fe_t in) {
  mpn_copyi(out, in, LIMBS);
}

static void fe_reduce_once(fe_t out, const mp_limb_t *in, mp_limb_t carry) {
  if (0 != carry || 0 <= mpn_cmp(in, constants.prime, LIMBS)) {
    mpn_sub_n(out, in, constants.prime, LIMBS);
  } else {
    mpn_copyi(out, in, LIMBS);
  }
}

static void fe_mul(fe_t out, const fe_t a, const fe_t b) {
  mp_limb_t t[2 * LIMBS + 1];
  mpn_mul_n(t, a, b, LIMBS);
  t[2 * LIMBS] = 0;
  // word by word Montgomery reduction, the result is below 2p
  for (size_t i = 0; i < LIMBS; i++) {
    mp_limb_t carry =
        mpn_addmul_1(t + i, constants.prime, LIMBS, t[i] * constants.prime_inv);
    mpn_add_1(t + i + LIMBS, t + i + LIMBS, LIMBS + 1 - i, carry);
  }
  fe_reduce_once(out, t + LIMBS, t[2 * LIMBS]);
}

static void fe_add(fe_t out, const fe_t a, const fe_t b) {
  mp_limb_t carry = mpn_add_n(out, a, b, LIMBS);
  fe_reduce_once(out, out, carry);
}

static void fe_sub(fe_t out, const fe_t a, const fe_t b) {
  if (0 != mpn_sub_n(out, a, b, LIMBS)) {
    mpn_add_n(out, out, constants.prime, LIMBS);
  }
}

static bool fe_equal(const fe_t a, const fe_t b) {
  return 0 == mpn_cmp(a, b, LIMBS);
}

static void fe_from_mpz(fe_t out, const mpz_t in) {
  fe_t plain = {0};
  mpn_copyi(plain, mpz_limbs_read(in), mpz_size(in));
  fe_mul(out, plain, constants.r2);
}

static void fe_to_mpz(mpz_t out, const fe_t in) {
  const fe_t unit = {1};
  mp_ptr limbs = mpz_limbs_write(out, LIMBS);
  fe_mul(limbs, in, unit);
  mpz_limbs_finish(out, LIMBS);
}

static bool fe_is_odd(const fe_t a) {
  const fe_t unit = {1};
  fe_t plain = {0};
  fe_mul(plain, a, unit);
  return plain[0] & 1;
}

static void fe_pow(fe_t out, const fe_t base, const mpz_t exponent) {
  fe_t b = {0};
  fe_copy(b, base);
  fe_copy(out, constants.one);
  for (int bit = (int)mpz_sizeinbase(exponent, 2) - 1; 0 <= bit; bit--) {
    fe_mul(out, out, out);
    if (mpz_tstbit(exponent, bit)) {
      fe_mul(out, out, b);
    }
  }
}

static void fe_invert(fe_t out, const fe_t a) {
  mpz_t value;
  mpz_init(value);
  fe_to_mpz(value, a);
  mpz_invert(value, value, constants.p);
  fe_from_mpz(out, value);
  mpz_clear(value);
}

static bool fe_sqrt_ratio(fe_t out, const fe_t num, const fe_t div) {
  // sqrt_ratio: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.8 "Group
  // Hash into Pallas and Vesta", p.116 v^(2^32 - 1) by doubling the run of
  // ones: v^(2^k - 1) -> v^(2^2k - 1)
  fe_t v_pow = {0}, t = {0}, x = {0}, r = {0}, b = {0};
  fe_copy(v_pow, div);
  for (uint32_t k = 1; k < PALLAS_TWO_ADICITY; k <<= 1) {
    fe_copy(t, v_pow);
    for (uint32_t j = 0; j < k; j++) {
      fe_mul(t, t, t);
    }
    fe_mul(v_pow, t, v_pow);
  }
  // w = (u v^(2^33 - 1))^((t - 1) / 2) v^(2^32 - 1), x = w u, r = w^2 u v;
  // then x^2 = r (u / v) and r = (u / v)^t lies in the 2^32 subgroup
  fe_mul(t, v_pow, v_pow);
  fe_mul(t, t, div);
  fe_mul(t, t, num);
  fe_pow(t, t, constants.t_half);
  fe_mul(t, t, v_pow);
  fe_mul(x, t, num);
  fe_mul(r, t, div);
  fe_mul(r, r, x);

  bool is_square = true;
  uint32_t m = PALLAS_TWO_ADICITY;
  while (!fe_equal(r, constants.one) && !fe_equal(r, constants.zero)) {
    // least i with r^(2^i) == 1
    uint32_t i = 0;
    fe_copy(b, r);
    while (!fe_equal(b, constants.one) && i < m) {
      fe_mul(b, b, b);
      i++;
    }
    if (i >= m) {
      if (!is_square) {
        break;
      }
      // u / v is not a square: switch to sqrt(ROOT u / v) with
      // x *= ROOT^((t + 1) / 2), r *= ROOT^t
      is_square = false;
      fe_mul(x, x, constants.c7);
      fe_mul(r, r, constants.c6);
      continue;
    }
    // with c = ROOT^(2^(32 - m)): b = c^(2^(m - i - 1)) = ROOT^(2^(31 - i))
    fe_mul(x, x, constants.root_pow[PALLAS_TWO_ADICITY - 1 - i]);
    fe_mul(r, r, constants.root_pow[PALLAS_TWO_ADICITY - i]);
    m = i;
  }
  if (fe_equal(r, constants.zero)) {
    fe_copy(x, constants.zero);
  }
  fe_copy(out, x);
  return is_square;
}

static void jacobian_double(const fe_t a, pallas_jacobian_t *p) {
  fe_t xx = {0}, yy = {0}, yyyy = {0}, zz = {0}, s = {0}, m = {0}, t = {0};
  fe_mul(xx, p->x, p->x);
  fe_mul(yy, p->y, p->y);
  fe_mul(yyyy, yy, yy);
  fe_mul(zz, p->z, p->z);
  // s = 2 ((x + yy)^2 - xx - yyyy)
  fe_add(s, p->x, yy);
  fe_mul(s, s, s);
  fe_sub(s, s, xx);
  fe_sub(s, s, yyyy);
  fe_add(s, s, s);
  // m = 3 xx + a zz^2
  fe_add(m, xx, xx);
  fe_add(m, m, xx);
  if (!fe_equal(a, constants.zero)) {
    fe_mul(t, zz, zz);
    fe_mul(t, t, a);
    fe_add(m, m, t);
  }
  // z3 = (y + z)^2 - yy - zz, x3 = m^2 - 2 s, y3 = m (s - x3) - 8 yyyy
  fe_add(p->z, p->y, p->z);
  fe_mul(p->z, p->z, p->z);
  fe_sub(p->z, p->z, yy);
  fe_sub(p->z, p->z, zz);
  fe_mul(p->x, m, m);
  fe_sub(p->x, p->x, s);
  fe_sub(p->x, p->x, s);
  fe_sub(s, s, p->x);
  fe_mul(p->y, m, s);
  fe_add(yyyy, yyyy, yyyy);
  fe_add(yyyy, yyyy, yyyy);
  fe_add(yyyy, yyyy, yyyy);
  fe_sub(p->y, p->y, yyyy);
}

static void jacobian_add(const fe_t a,
                         const pallas_jacobian_t *p,
                         pallas_jacobian_t *q) {
  if (fe_equal(p->z, constants.zero)) {
    return;
  }
  if (fe_equal(q->z, constants.zero)) {
    *q = *p;
    return;
  }
  fe_t z1z1 = {0}, z2z2 = {0}, u1 = {0}, u2 = {0}, s1 = {0}, s2 = {0};
  fe_t h = {0}, i = {0}, j = {0}, r = {0}, v = {0};
  fe_mul(z1z1, p->z, p->z);
  fe_mul(z2z2, q->z, q->z);
  fe_mul(u1, p->x, z2z2);
  fe_mul(u2, q->x, z1z1);
  fe_mul(s1, p->y, q->z);
  fe_mul(s1, s1, z2z2);
  fe_mul(s2, q->y, p->z);
  fe_mul(s2, s2, z1z1);
  fe_sub(h, u2, u1);
  fe_sub(r, s2, s1);
  if (fe_equal(h, constants.zero)) {
    if (fe_equal(r, constants.zero)) {
      jacobian_double(a, q);
    } else {
      // q = -p
      fe_copy(q->z, constants.zero);
    }
    return;
  }
  // i = (2h)^2, j = h i, r = 2 (s2 - s1), v = u1 i
  fe_add(i, h, h);
  fe_mul(i, i, i);
  fe_mul(j, h, i);
  fe_add(r, r, r);
  fe_mul(v, u1, i);
  // z3 = ((z1 + z2)^2 - z1z1 - z2z2) h
  fe_add(q->z, p->z, q->z);
  fe_mul(q->z, q->z, q->z);
  fe_sub(q->z, q->z, z1z1);
  fe_sub(q->z, q->z, z2z2);
  fe_mul(q->z, q->z, h);
  // x3 = r^2 - j - 2 v, y3 = r (v - x3) - 2 s1 j
  fe_mul(q->x, r, r);
  fe_sub(q->x, q->x, j);
  fe_sub(q->x, q->x, v);
  fe_sub(q->x, q->x, v);
  fe_sub(v, v, q->x);
  fe_mul(q->y, r, v);
  fe_mul(s1, s1, j);
  fe_add(s1, s1, s1);
  fe_sub(q->y, q->y, s1);
}

static void hash_to_field(const char *domain,
                          const uint8_t *msg,
                          size_t msg_len,
                          mpz_t u0,
                          mpz_t u1) {
  // hash_to_field^XMD:BLAKE2b: Zcash Protocol Spec v2026.9.1 [NU7],
  // section 5.4.9.8, p.115
  const uint8_t zero_block[PALLAS_HASH_TO_FIELD_BLOCK] = {0};
  const uint8_t length_tag[3] = {0, PALLAS_HASH_TO_FIELD_CHUNK * 2, 0};
  uint8_t dst_len =
      (uint8_t)(strlen(domain) + 1 + strlen(PALLAS_HASH_TO_CURVE_ID) +
                strlen(PALLAS_HASH_TO_CURVE_SUITE));
  uint8_t b_0[PALLAS_HASH_TO_FIELD_CHUNK] = {0};
  uint8_t b_1[PALLAS_HASH_TO_FIELD_CHUNK] = {0};
  uint8_t b_2[PALLAS_HASH_TO_FIELD_CHUNK] = {0};
  blake2b_state ctx = {0};

  // the domain separation tag: domain || "-" || curve id || suite || length
#define PALLAS_HASH_DST(ctx)                                                   \
  do {                                                                         \
    blake2b_Update(&(ctx), (const uint8_t *)domain, strlen(domain));           \
    blake2b_Update(&(ctx), (const uint8_t *)"-", 1);                           \
    blake2b_Update(&(ctx),                                                     \
                   (const uint8_t *)PALLAS_HASH_TO_CURVE_ID,                   \
                   strlen(PALLAS_HASH_TO_CURVE_ID));                           \
    blake2b_Update(&(ctx),                                                     \
                   (const uint8_t *)PALLAS_HASH_TO_CURVE_SUITE,                \
                   strlen(PALLAS_HASH_TO_CURVE_SUITE));                        \
    blake2b_Update(&(ctx), &dst_len, 1);                                       \
  } while (0)

  blake2b_Init(&ctx, PALLAS_HASH_TO_FIELD_CHUNK);
  blake2b_Update(&ctx, zero_block, sizeof(zero_block));
  blake2b_Update(&ctx, msg, msg_len);
  blake2b_Update(&ctx, length_tag, sizeof(length_tag));
  PALLAS_HASH_DST(ctx);
  blake2b_Final(&ctx, b_0, sizeof(b_0));

  const uint8_t one = 1;
  blake2b_Init(&ctx, PALLAS_HASH_TO_FIELD_CHUNK);
  blake2b_Update(&ctx, b_0, sizeof(b_0));
  blake2b_Update(&ctx, &one, 1);
  PALLAS_HASH_DST(ctx);
  blake2b_Final(&ctx, b_1, sizeof(b_1));

  const uint8_t two = 2;
  for (size_t i = 0; i < sizeof(b_0); i++) {
    b_0[i] ^= b_1[i];
  }
  blake2b_Init(&ctx, PALLAS_HASH_TO_FIELD_CHUNK);
  blake2b_Update(&ctx, b_0, sizeof(b_0));
  blake2b_Update(&ctx, &two, 1);
  PALLAS_HASH_DST(ctx);
  blake2b_Final(&ctx, b_2, sizeof(b_2));
#undef PALLAS_HASH_DST

  // the hash outputs are read as big-endian integers
  mpz_import(u0, sizeof(b_1), 1, 1, 1, 0, b_1);
  mpz_mod(u0, u0, constants.p);
  mpz_import(u1, sizeof(b_2), 1, 1, 1, 0, b_2);
  mpz_mod(u1, u1, constants.p);
}

static void map_to_curve_simple_swu(const mpz_t u_int,
                                    pallas_jacobian_t *point) {
  // map_to_curve_simple_swu^iso-P: Zcash Protocol Spec v2026.9.1 [NU7],
  // section 5.4.9.8, p.116
  fe_t u = {0}, z_u2 = {0}, ta = {0}, num_x1 = {0}, div = {0}, div3 = {0};
  fe_t num_gx1 = {0}, tmp = {0}, y = {0};
  fe_from_mpz(u, u_int);

  // z_u2 = Z u^2, ta = z_u2^2 + z_u2
  fe_mul(z_u2, u, u);
  fe_mul(z_u2, z_u2, constants.z);
  fe_mul(ta, z_u2, z_u2);
  fe_add(ta, ta, z_u2);

  // num_x1 = b (ta + 1), div = a (ta == 0 ? Z : -ta)
  fe_add(num_x1, ta, constants.one);
  fe_mul(num_x1, num_x1, constants.iso_b);
  if (fe_equal(ta, constants.zero)) {
    fe_copy(div, constants.z);
  } else {
    fe_sub(div, constants.zero, ta);
  }
  fe_mul(div, div, constants.iso_a);

  // num_gx1 = (num_x1^2 + a div^2) num_x1 + b div^3
  fe_mul(div3, div, div);
  fe_mul(tmp, div3, constants.iso_a);
  fe_mul(div3, div3, div);
  fe_mul(num_gx1, num_x1, num_x1);
  fe_add(num_gx1, num_gx1, tmp);
  fe_mul(num_gx1, num_gx1, num_x1);
  fe_mul(tmp, div3, constants.iso_b);
  fe_add(num_gx1, num_gx1, tmp);

  if (!fe_sqrt_ratio(y, num_gx1, div3)) {
    // x2 = z_u2 x1 and y2 = theta z_u2 u y1
    fe_mul(num_x1, num_x1, z_u2);
    fe_mul(y, y, constants.theta);
    fe_mul(y, y, z_u2);
    fe_mul(y, y, u);
  }
  // sign of y must match the sign (parity) of u
  if ((bool)mpz_tstbit(u_int, 0) != fe_is_odd(y)) {
    fe_sub(y, constants.zero, y);
  }

  // affine (num_x / div, y) as Jacobian (num_x div, y div^3, div)
  fe_mul(point->x, num_x1, div);
  fe_mul(point->y, y, div3);
  fe_copy(point->z, div);
}

static void iso_map(const pallas_jacobian_t *in, pallas_jacobian_t *out) {
  // iso_map^P: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.8, p.115
  const fe_t *k = constants.iso;
  fe_t z2 = {0}, z3 = {0}, z4 = {0}, z6 = {0}, t = {0};
  fe_t num_x = {0}, div_x = {0}, num_y = {0}, div_y = {0}, zo = {0};
  fe_mul(z2, in->z, in->z);
  fe_mul(z3, z2, in->z);
  fe_mul(z4, z2, z2);
  fe_mul(z6, z3, z3);

  // num_x = ((k0 x + k1 z^2) x + k2 z^4) x + k3 z^6
  fe_mul(num_x, k[0], in->x);
  fe_mul(t, k[1], z2);
  fe_add(num_x, num_x, t);
  fe_mul(num_x, num_x, in->x);
  fe_mul(t, k[2], z4);
  fe_add(num_x, num_x, t);
  fe_mul(num_x, num_x, in->x);
  fe_mul(t, k[3], z6);
  fe_add(num_x, num_x, t);

  // div_x = (z^2 x + k4 z^4) x + k5 z^6
  fe_mul(div_x, z2, in->x);
  fe_mul(t, k[4], z4);
  fe_add(div_x, div_x, t);
  fe_mul(div_x, div_x, in->x);
  fe_mul(t, k[5], z6);
  fe_add(div_x, div_x, t);

  // num_y = y (((k6 x + k7 z^2) x + k8 z^4) x + k9 z^6)
  fe_mul(num_y, k[6], in->x);
  fe_mul(t, k[7], z2);
  fe_add(num_y, num_y, t);
  fe_mul(num_y, num_y, in->x);
  fe_mul(t, k[8], z4);
  fe_add(num_y, num_y, t);
  fe_mul(num_y, num_y, in->x);
  fe_mul(t, k[9], z6);
  fe_add(num_y, num_y, t);
  fe_mul(num_y, num_y, in->y);

  // div_y = (((x + k10 z^2) x + k11 z^4) x + k12 z^6) z^3
  fe_mul(t, k[10], z2);
  fe_add(div_y, in->x, t);
  fe_mul(div_y, div_y, in->x);
  fe_mul(t, k[11], z4);
  fe_add(div_y, div_y, t);
  fe_mul(div_y, div_y, in->x);
  fe_mul(t, k[12], z6);
  fe_add(div_y, div_y, t);
  fe_mul(div_y, div_y, z3);

  // zo = div_x div_y, xo = num_x div_y zo, yo = num_y div_x zo^2; the kernel
  // of the isogeny gives zo = 0, the identity
  fe_mul(zo, div_x, div_y);
  fe_mul(out->x, num_x, div_y);
  fe_mul(out->x, out->x, zo);
  fe_mul(t, zo, zo);
  fe_mul(out->y, num_y, div_x);
  fe_mul(out->y, out->y, t);
  fe_copy(out->z, zo);
}

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

void pallas_init(void) {
  // Checked equal to Zcash Protocol Spec v2026.9.1 [NU7]: q_P, r_P = q_V
  // (section 5.4.9.6, p.112); a_iso-P, b_iso-P = 1265, the 13 constants C_P
  // (section 5.4.9.8, p.114) and Z_iso = -13 (p.116).
  const char *iso_constants[PALLAS_ISOGENY_COUNT] = {PALLAS_ISOGENY_CONSTANTS};
  mpz_t value;
  mpz_init(value);

  mpz_init_set_str(constants.p, PALLAS_P_MINUS_1, SIZE_HEX);
  mpz_add_ui(constants.p, constants.p, 1);
  mpz_init_set_str(constants.q, PALLAS_Q_MINUS_1, SIZE_HEX);
  mpz_add_ui(constants.q, constants.q, 1);
  mpz_init_set_str(constants.t_half, PALLAS_P_MINUS_1, SIZE_HEX);
  mpz_tdiv_q_2exp(constants.t_half, constants.t_half, PALLAS_TWO_ADICITY + 1);

  // Montgomery parameters: R = 2^256, prime_inv by Newton iteration
  memzero(constants.prime, sizeof(constants.prime));
  mpn_copyi(
      constants.prime, mpz_limbs_read(constants.p), mpz_size(constants.p));
  mp_limb_t inv = constants.prime[0];
  for (int i = 0; i < 6; i++) {
    inv *= 2 - constants.prime[0] * inv;
  }
  constants.prime_inv = -inv;
  mpz_set_ui(value, 1);
  mpz_mul_2exp(value, value, 2 * 8 * PALLAS_ENCODING_SIZE);
  mpz_mod(value, value, constants.p);
  memzero(constants.r2, sizeof(constants.r2));
  mpn_copyi(constants.r2, mpz_limbs_read(value), mpz_size(value));

  memzero(constants.zero, sizeof(constants.zero));
  mpz_set_ui(value, 1);
  fe_from_mpz(constants.one, value);
  mpz_set_ui(value, 5);
  fe_from_mpz(constants.pallas_b, value);
#define PALLAS_FE_FROM_HEX(fe, hex)                                            \
  do {                                                                         \
    mpz_set_str(value, (hex), SIZE_HEX);                                       \
    fe_from_mpz((fe), value);                                                  \
  } while (0)
  PALLAS_FE_FROM_HEX(constants.iso_a, PALLAS_ISO_A);
  PALLAS_FE_FROM_HEX(constants.iso_b, PALLAS_ISO_B);
  PALLAS_FE_FROM_HEX(constants.z, PALLAS_SSWU_Z);
  PALLAS_FE_FROM_HEX(constants.theta, PALLAS_SSWU_THETA);
  PALLAS_FE_FROM_HEX(constants.root_pow[0], PALLAS_ROOT_OF_UNITY);
  for (int i = 0; i < PALLAS_ISOGENY_COUNT; i++) {
    PALLAS_FE_FROM_HEX(constants.iso[i], iso_constants[i]);
  }
#undef PALLAS_FE_FROM_HEX

  for (int k = 1; k <= PALLAS_TWO_ADICITY; k++) {
    fe_mul(constants.root_pow[k],
           constants.root_pow[k - 1],
           constants.root_pow[k - 1]);
  }
  // c7 = ROOT^((t - 1) / 2) ROOT, c6 = c7^2 / ROOT = ROOT^t
  fe_pow(constants.c7, constants.root_pow[0], constants.t_half);
  fe_mul(constants.c6, constants.c7, constants.c7);
  fe_mul(constants.c6, constants.c6, constants.root_pow[0]);
  fe_mul(constants.c7, constants.c7, constants.root_pow[0]);

  mpz_clear(value);
}

void pallas_clear(void) {
  mpz_clear(constants.p);
  mpz_clear(constants.q);
  mpz_clear(constants.t_half);
  memzero(&constants, sizeof(constants));
}

void pallas_to_base(const uint8_t *in, mpz_t out) {
  // ToBase^Orchard: Zcash Protocol Spec v2026.9.1 [NU7], section 4.2.3, p.40
  mpz_import(out, PALLAS_WIDE_SIZE, -1, 1, 1, 0, in);
  mpz_mod(out, out, constants.p);
}

void pallas_to_scalar(const uint8_t *in, mpz_t out) {
  // ToScalar^Orchard: Zcash Protocol Spec v2026.9.1 [NU7], section 4.2.3, p.40
  mpz_import(out, PALLAS_WIDE_SIZE, -1, 1, 1, 0, in);
  mpz_mod(out, out, constants.q);
}

bool pallas_base_from_bytes(const uint8_t *in, mpz_t out) {
  mpz_import(out, PALLAS_ENCODING_SIZE, -1, 1, 1, 0, in);
  return 0 > mpz_cmp(out, constants.p);
}

void pallas_fe_to_bytes(const mpz_t in, uint8_t *out) {
  size_t count = 0;
  memzero(out, PALLAS_ENCODING_SIZE);
  mpz_export(out, &count, -1, 1, 1, 0, in);
}

void pallas_point_to_bytes(const mpz_curve_point *point, uint8_t *out) {
  // repr_P: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.6 "Pallas and
  // Vesta", p.113
  memzero(out, PALLAS_ENCODING_SIZE);
  if (mpz_curve_point_is_infinity(point)) {
    return;
  }
  pallas_fe_to_bytes(point->x, out);
  out[PALLAS_ENCODING_SIZE - 1] |= (uint8_t)(mpz_tstbit(point->y, 0) << 7);
}

bool pallas_point_from_bytes(const uint8_t *in, mpz_curve_point *point) {
  // abst_P: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.6 "Pallas and
  // Vesta", p.113
  uint8_t x_bytes[PALLAS_ENCODING_SIZE] = {0};
  memcpy(x_bytes, in, sizeof(x_bytes));
  int sign = x_bytes[PALLAS_ENCODING_SIZE - 1] >> 7;
  x_bytes[PALLAS_ENCODING_SIZE - 1] &= 0x7F;
  if (!pallas_base_from_bytes(x_bytes, point->x) ||
      (0 == mpz_cmp_ui(point->x, 0) && 0 == sign)) {
    // non-canonical x, or the encoding of the identity
    return false;
  }

  // y^2 = x^3 + 5
  fe_t x = {0}, y2 = {0}, y = {0};
  fe_from_mpz(x, point->x);
  fe_mul(y2, x, x);
  fe_mul(y2, y2, x);
  fe_add(y2, y2, constants.pallas_b);
  if (fe_equal(y2, constants.zero) || !fe_sqrt_ratio(y, y2, constants.one)) {
    return false;
  }
  if (fe_is_odd(y) != (bool)sign) {
    fe_sub(y, constants.zero, y);
  }
  fe_to_mpz(point->y, y);
  return true;
}

void pallas_point_to_jacobian(const mpz_curve_point *point,
                              pallas_jacobian_t *out) {
  if (mpz_curve_point_is_infinity(point)) {
    fe_copy(out->x, constants.zero);
    fe_copy(out->y, constants.one);
    fe_copy(out->z, constants.zero);
    return;
  }
  fe_from_mpz(out->x, point->x);
  fe_from_mpz(out->y, point->y);
  fe_copy(out->z, constants.one);
}

void pallas_jacobian_to_point(const pallas_jacobian_t *in,
                              mpz_curve_point *point) {
  if (fe_equal(in->z, constants.zero)) {
    mpz_curve_point_set_infinity(point);
    return;
  }
  // x = X / Z^2, y = Y / Z^3
  fe_t z_inv = {0}, z_inv2 = {0}, t = {0};
  fe_invert(z_inv, in->z);
  fe_mul(z_inv2, z_inv, z_inv);
  fe_mul(t, in->x, z_inv2);
  fe_to_mpz(point->x, t);
  fe_mul(t, in->y, z_inv2);
  fe_mul(t, t, z_inv);
  fe_to_mpz(point->y, t);
}

void pallas_hash_to_jacobian(const char *domain,
                             const uint8_t *msg,
                             size_t msg_len,
                             pallas_jacobian_t *point) {
  // GroupHash_P: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.8,
  // p.114-117 (see header)
  mpz_t u0, u1;
  pallas_jacobian_t q0, q1;
  mpz_init(u0);
  mpz_init(u1);

  hash_to_field(domain, msg, msg_len, u0, u1);
  map_to_curve_simple_swu(u0, &q0);
  map_to_curve_simple_swu(u1, &q1);
  // q1 = q0 + q1 on iso-Pallas
  jacobian_add(constants.iso_a, &q0, &q1);
  iso_map(&q1, point);

  mpz_clear(u0);
  mpz_clear(u1);
}

void pallas_hash_to_curve(const char *domain,
                          const uint8_t *msg,
                          size_t msg_len,
                          mpz_curve_point *point) {
  // GroupHash_P: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.8,
  // p.114-117 (see header)
  pallas_jacobian_t jacobian;
  pallas_hash_to_jacobian(domain, msg, msg_len, &jacobian);
  pallas_jacobian_to_point(&jacobian, point);
}

bool pallas_incomplete_add(const pallas_jacobian_t *p, pallas_jacobian_t *q) {
  // incomplete addition: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.1.9
  // "Sinsemilla Hash Function", p.88
  if (fe_equal(p->z, constants.zero) || fe_equal(q->z, constants.zero)) {
    return false;
  }
  // equal x-coordinates: x1 z2^2 == x2 z1^2
  fe_t z1z1 = {0}, z2z2 = {0}, u1 = {0}, u2 = {0};
  fe_mul(z1z1, p->z, p->z);
  fe_mul(z2z2, q->z, q->z);
  fe_mul(u1, p->x, z2z2);
  fe_mul(u2, q->x, z1z1);
  if (fe_equal(u1, u2)) {
    return false;
  }
  jacobian_add(constants.zero, p, q);
  return true;
}

void pallas_point_add(const mpz_curve_point *p, mpz_curve_point *q) {
  pallas_jacobian_t jp, jq;
  pallas_point_to_jacobian(p, &jp);
  pallas_point_to_jacobian(q, &jq);
  jacobian_add(constants.zero, &jp, &jq);
  pallas_jacobian_to_point(&jq, q);
}

void pallas_point_multiply(const mpz_t k,
                           const mpz_curve_point *p,
                           mpz_curve_point *res) {
  // most significant bit first double-and-add; k is not secret here
  pallas_jacobian_t base, acc;
  pallas_point_to_jacobian(p, &base);
  fe_copy(acc.x, constants.zero);
  fe_copy(acc.y, constants.one);
  fe_copy(acc.z, constants.zero);
  for (int bit = (int)mpz_sizeinbase(k, 2) - 1; 0 <= bit; bit--) {
    if (!fe_equal(acc.z, constants.zero)) {
      jacobian_double(constants.zero, &acc);
    }
    if (mpz_tstbit(k, bit)) {
      jacobian_add(constants.zero, &base, &acc);
    }
  }
  pallas_jacobian_to_point(&acc, res);
}
