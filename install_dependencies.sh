#!/bin/bash
# Installation script for Interface LCD on Raspbian

echo "Interface LCD - Raspbian Dependencies Installer"
echo "================================================"

# Update package lists
echo "Updating package lists..."
sudo apt-get update

# Install essential build tools
echo "Installing build tools..."
sudo apt-get install -y build-essential cmake git

# Install PNG library
echo "Installing libpng development files..."
sudo apt-get install -y libpng-dev

# Install FFTW3 for spectrum analyzer
echo "Installing FFTW3 library for audio spectrum analysis..."
sudo apt-get install -y libfftw3-dev libfftw3-single3 libfftw3-double3

# Install framebuffer utilities (optional but useful)
echo "Installing framebuffer utilities..."
sudo apt-get install -y fbi fbcat

# Check if running on Raspberry Pi
if grep -q "Raspberry" /proc/device-tree/model 2>/dev/null; then
    echo "Raspberry Pi detected!"
    echo "Installing additional Raspbian packages..."
    
    # GPU-related packages for better graphics performance
    sudo apt-get install -y libraspberrypi-dev libraspberrypi-doc
fi

echo ""
echo "Installation complete!"
echo ""
echo "Next steps:"
echo "1. Navigate to the project directory"
echo "2. Run: cmake -S . -B build"
echo "3. Run: cmake --build build"
echo "4. Run the application with: ./build/interface_lcd"
echo ""
echo "Note: The application requires access to /dev/fb0"
echo "If you get permission denied, try:"
echo "  sudo ./build/interface_lcd"
echo "Or add your user to the video group:"
echo "  sudo usermod -a -G video $USER"
echo "  # Then log out and log in again"
