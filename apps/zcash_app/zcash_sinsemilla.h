/**
 * @file    zcash_sinsemilla.h
 * @author  Cypherock X1 Team
 * @brief   Sinsemilla note commitment for Zcash Orchard notes
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 */
#ifndef ZCASH_SINSEMILLA_H
#define ZCASH_SINSEMILLA_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include <stdbool.h>
#include <stdint.h>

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
 * @brief Computes the extracted Orchard note commitment
 * cmx = x(NoteCommit(g_d, pk_d, v, rho, psi, rcm)).
 * @details Packs the NoteCommit message and calls sinsemilla_commit() of
 * mpz_sinsemilla.h. The Sinsemilla points S[i] are derived on the fly with
 * hash-to-curve, no table is stored. Requires pallas_init().
 * Zcash Protocol Spec v2026.9.1 [NU7],
 * https://zips.z.cash/protocol/protocol.pdf
 * - NoteCommit^Orchard = SinsemillaCommit("z.cash:Orchard-NoteCommit",
 *   g_d || pk_d || I2LEBSP_64(v) || rho || psi): section 5.4.8.4 "Sinsemilla
 *   commitments", p.105
 * - SinsemillaCommit = SinsemillaHashToPoint(D || "-M", M) +
 *   [rcm] GroupHash_P(D || "-r", ""): section 5.4.8.4, p.105
 * - SinsemillaHashToPoint: k = 10, Acc = Q(D), Acc = (Acc + S(m_i)) + Acc
 *   (incomplete addition): section 5.4.1.9 "Sinsemilla Hash Function", p.88-89
 * - cmx = Extract_P(NoteCommit): section 4.7.3 "Sending Notes (Orchard)",
 *   p.51; Extract_P: section 5.4.9.7 "Coordinate Extractor for Pallas", p.113
 *
 * @param[in] g_d The compressed diversified base, 32 bytes
 * @param[in] pk_d The compressed diversified transmission key, 32 bytes
 * @param[in] value The note value in zatoshi
 * @param[in] rho The canonical encoding of rho, 32 bytes
 * @param[in] psi The canonical encoding of psi, 32 bytes
 * @param[in] rcm The commitment trapdoor, reduced modulo q
 * @param[out] cmx The x-coordinate of the commitment, 32 bytes
 *
 * @return bool Indicating if the commitment is defined (no exceptional case
 * of the incomplete addition was hit)
 */
bool zcash_sinsemilla_note_commit(const uint8_t *g_d,
                                  const uint8_t *pk_d,
                                  uint64_t value,
                                  const uint8_t *rho,
                                  const uint8_t *psi,
                                  const mpz_t rcm,
                                  uint8_t *cmx);

#endif /* ZCASH_SINSEMILLA_H */
