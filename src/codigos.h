#pragma once

// ============================================================
//  LISTA DE CÓDIGOS PARA GRAVAÇÃO NAS TAGS RFID
//  Edite apenas este arquivo para adicionar/remover códigos.
//  Máximo de 16 caracteres por código (bloco MIFARE = 16 bytes).
// ============================================================

const char* const CODIGOS[] = {
  "FUNC001",
  "FUNC002",
  "FUNC003",
  "FUNC004",
  "FUNC005",
};

const uint8_t TOTAL_CODIGOS = sizeof(CODIGOS) / sizeof(CODIGOS[0]);
