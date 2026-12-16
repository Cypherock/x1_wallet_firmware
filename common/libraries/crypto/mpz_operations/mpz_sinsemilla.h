/**
 * @file    mpz_sinsemilla.h
 * @author  Cypherock X1 Team
 * @brief   Sinsemilla hash and commitment on the Pallas curve (Zcash Orchard)
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef MPZ_SINSEMILLA_H
#define MPZ_SINSEMILLA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mini-gmp.h"
#include "mpz_ecdsa.h"
#include "mpz_pallas.h"

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Computes SinsemillaHashToPoint(D, M) for Q = Q(D) given as a point.
 * @details The Sinsemilla points S(j) are derived on the fly with
 * hash-to-curve, no table is stored. Requires pallas_init().
 * Zcash Protocol Spec v2026.9.1 [NU7],
 * https://zips.z.cash/protocol/protocol.pdf
 * - SinsemillaHashToPoint: k = 10, Acc = Q(D), Acc = (Acc + S(m_i)) + Acc
 *   (incomplete addition): section 5.4.1.9 "Sinsemilla Hash Function", p.88-89
 * - S(j) = GroupHash_P("z.cash:SinsemillaS", I2LEOSP_32(j)): section 5.4.1.9,
 *   p.88
 *
 * @param[in] q The point Q(D) of the domain
 * @param[in] msg The message bits, least significant bit of each byte first
 * @param[in] msg_bits The number of message bits, padded with zero bits to a
 * multiple of 10
 * @param[out] out The resulting point
 *
 * @return bool Indicating if the hash is defined (no exceptional case of the
 * incomplete addition was hit)
 */
bool sinsemilla_hash_to_point(const mpz_curve_point *q,
                              const uint8_t *msg,
                              size_t msg_bits,
                              pallas_jacobian_t *out);

/**
 * @brief Computes SinsemillaCommit = SinsemillaHashToPoint(D || "-M", M) +
 * [rcm] R for Q = Q(D || "-M") and R = GroupHash_P(D || "-r", "") given as
 * points.
 * @details Zcash Protocol Spec v2026.9.1 [NU7], section 5.4.8.4 "Sinsemilla
 * commitments", p.105. Requires pallas_init().
 *
 * @param[in] q The point Q(D || "-M")
 * @param[in] r The point R of the domain
 * @param[in] rcm The commitment trapdoor, reduced modulo q
 * @param[in] msg The message bits, least significant bit of each byte first
 * @param[in] msg_bits The number of message bits
 * @param[out] out The commitment, must be initialized
 *
 * @return bool Indicating if the commitment is defined (no exceptional case
 * of the incomplete addition was hit)
 */
bool sinsemilla_commit(const mpz_curve_point *q,
                       const mpz_curve_point *r,
                       const mpz_t rcm,
                       const uint8_t *msg,
                       size_t msg_bits,
                       mpz_curve_point *out);

#endif /* MPZ_SINSEMILLA_H */
