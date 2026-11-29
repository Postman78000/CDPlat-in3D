#!/bin/bash

# Script d'installation de expect pour l'appairage automatique Bluetooth

echo "🔍 Vérification de expect..."

if command -v expect &> /dev/null; then
    echo "✓ expect est déjà installé"
    expect -v
    exit 0
fi

echo "📦 Installation de expect..."

# Détecter le gestionnaire de paquets
if command -v apt-get &> /dev/null; then
    echo "   Utilisation de apt-get..."
    sudo apt-get update && sudo apt-get install -y expect
elif command -v yum &> /dev/null; then
    echo "   Utilisation de yum..."
    sudo yum install -y expect
elif command -v pacman &> /dev/null; then
    echo "   Utilisation de pacman..."
    sudo pacman -S --noconfirm expect
else
    echo "✗ Gestionnaire de paquets non reconnu"
    echo "   Installez manuellement 'expect' pour améliorer la compatibilité Bluetooth"
    exit 1
fi

if command -v expect &> /dev/null; then
    echo "✓ expect installé avec succès"
    expect -v
else
    echo "✗ Échec de l'installation de expect"
    exit 1
fi
