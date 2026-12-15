/**
 * @file    zcash_pallas.h
 * @author  Cypherock X1 Team
 * @brief   Pallas curve arithmetic and hash-to-curve for Zcash Orchard notes
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_PALLAS_H
#define ZCASH_PALLAS_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mini-gmp.h"
#include "mpz_ecdsa.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

// little-endian encoding of a field element or a compressed point
#define ZCASH_PALLAS_ENCODING_SIZE 32
// uniform bytes reduced into a field element (ToBase / ToScalar)
#define ZCASH_PALLAS_WIDE_SIZE 64
// limbs of a 256-bit field element
#define ZCASH_PALLAS_LIMBS (ZCASH_PALLAS_ENCODING_SIZE / sizeof(mp_limb_t))

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

// Pallas point in Jacobian coordinates (x / z^2, y / z^3), Montgomery form;
// z = 0 is the identity
typedef struct {
  mp_limb_t x[ZCASH_PALLAS_LIMBS];
  mp_limb_t y[ZCASH_PALLAS_LIMBS];
  mp_limb_t z[ZCASH_PALLAS_LIMBS];
} zcash_pallas_jacobian_t;

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Initializes the Pallas curve, the iso-Pallas curve and the
 * hash-to-curve constants. Must be paired with zcash_pallas_clear().
 * @details Pallas y^2 = x^3 + 5 over F_qP: Zcash Protocol Spec v2026.9.1
 * [NU7], section 5.4.9.6 "Pallas and Vesta", p.112,
 * https://zips.z.cash/protocol/protocol.pdf. iso-Pallas a_iso-P, b_iso-P =
 * 1265 and the 13 iso_map constants: section 5.4.9.8 "Group Hash into Pallas
 * and Vesta", p.114.
 */
void zcash_pallas_init(void);

/**
 * @brief Frees the memory held by the curve constants.
 */
void zcash_pallas_clear(void);

/**
 * @brief Reduces 64 little-endian bytes modulo the base field prime p
 * (ToBase^Orchard).
 * @details Zcash Protocol Spec v2026.9.1 [NU7], section 4.2.3 "Orchard Key
 * Components", p.40: ToBase^Orchard(x) := LEOS2IP_512(x) (mod q_P).
 *
 * @param[in] in 64 uniform bytes
 * @param[out] out The reduced element, must be initialized
 */
void zcash_pallas_to_base(const uint8_t *in, mpz_t out);

/**
 * @brief Reduces 64 little-endian bytes modulo the scalar field prime q
 * (ToScalar^Orchard).
 * @details Zcash Protocol Spec v2026.9.1 [NU7], section 4.2.3 "Orchard Key
 * Components", p.40: ToScalar^Orchard(x) := LEOS2IP_512(x) (mod r_P).
 *
 * @param[in] in 64 uniform bytes
 * @param[out] out The reduced element, must be initialized
 */
void zcash_pallas_to_scalar(const uint8_t *in, mpz_t out);

/**
 * @brief Decodes the canonical little-endian encoding of a base field element.
 *
 * @param[in] in 32 bytes
 * @param[out] out The decoded element, must be initialized
 *
 * @return bool Indicating if the encoding is canonical (less than p)
 */
bool zcash_pallas_base_from_bytes(const uint8_t *in, mpz_t out);

/**
 * @brief Encodes a field element as 32 little-endian bytes.
 *
 * @param[in] in The element, already reduced
 * @param[out] out 32 bytes
 */
void zcash_pallas_fe_to_bytes(const mpz_t in, uint8_t *out);

/**
 * @brief Encodes a Pallas point as x in little-endian with the parity of y in
 * the top bit. The identity is encoded as 32 zero bytes.
 * @details repr_P: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.6
 * "Pallas and Vesta", p.113.
 *
 * @param[in] point The point
 * @param[out] out 32 bytes
 */
void zcash_pallas_point_to_bytes(const mpz_curve_point *point, uint8_t *out);

/**
 * @brief Decodes a compressed Pallas point that is not the identity.
 * @details abst_P: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.6
 * "Pallas and Vesta", p.113. pk_d MUST be rejected if abst_P returns bottom or
 * the identity: section 5.6.4.2 "Orchard Raw Payment Addresses", p.125.
 *
 * @param[in] in 32 bytes
 * @param[out] point The decoded point, must be initialized
 *
 * @return bool Indicating if the bytes encode a point on the curve
 */
bool zcash_pallas_point_from_bytes(const uint8_t *in, mpz_curve_point *point);

/**
 * @brief Hashes a message to a Pallas point as pasta_curves hash_to_curve:
 * BLAKE2b expand-message, simplified SWU on iso-Pallas and the 3-isogeny.
 * @details GroupHash_P, hash_to_field XMD:BLAKE2b, sqrt_ratio, Z_iso = -13 and
 * iso_map: Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.9.8 "Group Hash
 * into Pallas and Vesta", p.114-117, https://zips.z.cash/protocol/protocol.pdf
 * Used for g_d = GroupHash_P("z.cash:Orchard-gd", d): section 5.4.1.6
 * "DiversifyHash^Sapling and DiversifyHash^Orchard Hash Functions", p.85, and
 * S(j) = GroupHash_P("z.cash:SinsemillaS", I2LEOSP_32(j)): section 5.4.1.9
 * "Sinsemilla Hash Function", p.88.
 * theta_iso := sqrt(Z_iso / lambda) with lambda "any fixed nonsquare", p.116;
 * this code uses lambda = ZCASH_PALLAS_ROOT_OF_UNITY.
 * Gap: the spec does not print the values of lambda and theta (the choice "is
 * also arbitrary and will not affect the output", p.116). Their hex values in
 * zcash_pallas_constants.h are generated from pasta_curves 0.6; checked that
 * lambda is a nonsquare mod q_P and theta^2 * lambda = Z_iso (mod q_P).
 *
 * @param[in] domain The domain prefix, a NULL terminated string
 * @param[in] msg The message
 * @param[in] msg_len The length of the message
 * @param[out] point The resulting point, must be initialized
 */
void zcash_pallas_hash_to_curve(const char *domain,
                                const uint8_t *msg,
                                size_t msg_len,
                                mpz_curve_point *point);

/**
 * @brief Same as zcash_pallas_hash_to_curve, with the Jacobian result.
 *
 * @param[in] domain The domain prefix, a NULL terminated string
 * @param[in] msg The message
 * @param[in] msg_len The length of the message
 * @param[out] point The resulting point
 */
void zcash_pallas_hash_to_jacobian(const char *domain,
                                   const uint8_t *msg,
                                   size_t msg_len,
                                   zcash_pallas_jacobian_t *point);

/**
 * @brief Converts an affine point to Jacobian coordinates.
 *
 * @param[in] point The affine point
 * @param[out] out The Jacobian point
 */
void zcash_pallas_point_to_jacobian(const mpz_curve_point *point,
                                    zcash_pallas_jacobian_t *out);

/**
 * @brief Converts a Jacobian point to affine coordinates (one inversion).
 *
 * @param[in] in The Jacobian point
 * @param[out] point The affine point, must be initialized
 */
void zcash_pallas_jacobian_to_point(const zcash_pallas_jacobian_t *in,
                                    mpz_curve_point *point);

/**
 * @brief Incomplete addition q = p + q as the Sinsemilla spec, failing on the
 * exceptional cases (equal x-coordinates or the identity).
 * @details Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.1.9 "Sinsemilla
 * Hash Function", p.88 (incomplete addition on the Pallas curve).
 *
 * @param[in] p The first point
 * @param[in,out] q The second point, replaced by the sum
 *
 * @return bool false on an exceptional case, q is then unchanged
 */
bool zcash_pallas_incomplete_add(const zcash_pallas_jacobian_t *p,
                                 zcash_pallas_jacobian_t *q);

/**
 * @brief Adds two Pallas points: q = p + q.
 *
 * @param[in] p The first point
 * @param[in,out] q The second point, replaced by the sum
 */
void zcash_pallas_point_add(const mpz_curve_point *p, mpz_curve_point *q);

/**
 * @brief Multiplies a Pallas point by a scalar: res = [k] p. Not constant
 * time; only for values that are not secret to the host.
 *
 * @param[in] k The scalar
 * @param[in] p The point
 * @param[out] res The product, must be initialized and not alias p
 */
void zcash_pallas_point_multiply(const mpz_t k,
                                 const mpz_curve_point *p,
                                 mpz_curve_point *res);

#endif /* ZCASH_PALLAS_H */
