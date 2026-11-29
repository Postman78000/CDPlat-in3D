#!/bin/bash

set -e

echo "🔨 Compilation de auto_pairing_test..."
cmake --build build --target auto_pairing_test -j4

echo "✓ Compilation réussie!"
echo ""
echo "Lancement conseillé (défaut):"
echo "  sudo ./build/auto_pairing_test --type 0"
echo ""
echo "Autres modes disponibles:"
echo "  --type 1 : appairage auto input préféré"
echo "  --type 2 : sélection manuelle input + cache"
echo "  --type 3 : appairage auto output préféré"
echo "  --type 4 : sélection manuelle output + cache"
echo ""
echo "Note: les permissions root sont nécessaires pour accéder à /dev/input/."
