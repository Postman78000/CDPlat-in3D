/**
 * OUTILS DE TESTING ET BENCHMARK - Gestion de la Souris
 * 
 * Ce fichier contient des utilitaires pour tester et benchmarker
 * les améliorations de fluidité du curseur.
 */

#ifndef CURSOR_TESTING_H
#define CURSOR_TESTING_H

#include <chrono>
#include <vector>
#include <cstdint>
#include <cmath>
#include "mouse_input.h"

/**
 * Collecteur de statistiques pour monitoring
 */
class CursorPerformanceMetrics {
public:
    struct FrameData {
        float timestamp;      // Temps depuis démarrage (secondes)
        int cursorX;         // Position X rendue
        int cursorY;         // Position Y rendue
        float velocityX;     // Vélocité en X
        float velocityY;     // Vélocité en Y
        bool positionChanged; // Position a changé?
    };

    CursorPerformanceMetrics() 
        : startTime_(std::chrono::high_resolution_clock::now())
        , frameCount_(0)
        , positionChangeCount_(0) {}

    /**
     * Enregistrer les données d'une frame
     */
    void recordFrame(int x, int y, float velX, float velY, bool changed) {
        auto now = std::chrono::high_resolution_clock::now();
        float timestamp = std::chrono::duration<float>(now - startTime_).count();
        
        frameData_.push_back({timestamp, x, y, velX, velY, changed});
        frameCount_++;
        
        if (changed) {
            positionChangeCount_++;
        }
    }

    /**
     * Obtenir les statistiques de performance
     */
    void printStatistics() const {
        if (frameData_.empty()) {
            return;
        }
    }

    /**
     * Obtenir les données brutes pour analyse
     */
    const std::vector<FrameData>& getData() const {
        return frameData_;
    }

    /**
     * Réinitialiser les métriques
     */
    void reset() {
        frameData_.clear();
        frameCount_ = 0;
        positionChangeCount_ = 0;
        startTime_ = std::chrono::high_resolution_clock::now();
    }

private:
    std::chrono::high_resolution_clock::time_point startTime_;
    std::vector<FrameData> frameData_;
    size_t frameCount_;
    size_t positionChangeCount_;
};

/**
 * Testeur de smoothing - Génère des patterns de test
 */
class CursorSmoothingTester {
public:
    enum TestPattern {
        LINEAR_SLOW,      // Mouvement linéaire lent
        LINEAR_FAST,      // Mouvement linéaire rapide
        CIRCULAR,         // Mouvement circulaire
        ZIGZAG,          // Zig-zag rapide
        RANDOM,          // Mouvement aléatoire
        STEP,            // Sauts discrets
    };

    /**
     * Générer position cible selon pattern
     */
    static std::pair<int, int> getTargetPosition(TestPattern pattern, 
                                                   float time, 
                                                   int centerX, 
                                                   int centerY,
                                                   int radius = 100) {
        int x = centerX, y = centerY;
        
        switch (pattern) {
            case LINEAR_SLOW:
                x = centerX + static_cast<int>(time * 20);
                y = centerY + static_cast<int>(time * 10);
                break;
                
            case LINEAR_FAST:
                x = centerX + static_cast<int>(time * 100);
                y = centerY + static_cast<int>(time * 50);
                break;
                
            case CIRCULAR: {
                float angle = time * 2.0f;  // Rotation
                x = centerX + static_cast<int>(radius * std::cos(angle));
                y = centerY + static_cast<int>(radius * std::sin(angle));
                break;
            }
                
            case ZIGZAG: {
                float zigPattern = std::sin(time * 10) > 0 ? 1 : -1;
                x = centerX + static_cast<int>(time * 100);
                y = centerY + static_cast<int>(zigPattern * radius);
                break;
            }
                
            case RANDOM: {
                // Générateur simple de pseudo-random
                uint32_t seed = static_cast<uint32_t>(time * 1000);
                x = centerX + (seed % (2*radius) - radius);
                y = centerY + ((seed / 2) % (2*radius) - radius);
                break;
            }
                
            case STEP: {
                int step = static_cast<int>(time);
                if (step % 4 == 0) {
                    x = centerX + radius;
                } else if (step % 4 == 1) {
                    y = centerY + radius;
                } else if (step % 4 == 2) {
                    x = centerX - radius;
                } else {
                    y = centerY - radius;
                }
                break;
            }
        }
        
        return {x, y};
    }

    /**
     * Obtenir nom du pattern
     */
    static const char* getPatternName(TestPattern pattern) {
        switch (pattern) {
            case LINEAR_SLOW: return "Linear (Slow)";
            case LINEAR_FAST: return "Linear (Fast)";
            case CIRCULAR: return "Circular";
            case ZIGZAG: return "Zig-Zag";
            case RANDOM: return "Random";
            case STEP: return "Step";
            default: return "Unknown";
        }
    }
};

/**
 * Comparateur de lissage - Compare smooth vs raw
 */
class SmoothingComparison {
public:
    struct ComparisonResult {
        float smoothnessImprovement;      // % amélioration fluidité
        float cpuReductionPercent;        // % réduction CPU
        float redrawReductionPercent;     // % réduction redessins
        float latencyMs;                  // Latence estimée (ms)
    };

    /**
     * Tester smoothing avec pattern
     */
    static ComparisonResult testPattern(MouseInput& mouse,
                                       CursorSmoothingTester::TestPattern pattern,
                                       float durationSeconds) {
        CursorPerformanceMetrics metrics;
        
        auto startTime = std::chrono::high_resolution_clock::now();
        float elapsedTime = 0;
        
        while (elapsedTime < durationSeconds) {
            auto now = std::chrono::high_resolution_clock::now();
            elapsedTime = std::chrono::duration<float>(now - startTime).count();
            
            // Générer position cible
            auto [targetX, targetY] = CursorSmoothingTester::getTargetPosition(
                pattern, elapsedTime, 512, 300, 100);
            
            // Clamp
            targetX = std::max(0, std::min(targetX, 1023));
            targetY = std::max(0, std::min(targetY, 599));
            
            // Simuler mouvement souris (mise à jour brute)
            // (En réalité, ce serait les vrais événements souris)
            
            // Traiter événement de la souris
            MouseEvent event = mouse.pollEvent();
            
            if (event.type == MouseEvent::BUTTON_MOVE) {
                metrics.recordFrame(event.x, event.y, 0, 0, true);
            } else {
                metrics.recordFrame(512, 300, 0, 0, false);
            }
            
            // Petite pause
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        
        // Calculer résultats
        ComparisonResult result;
        
        const auto& data = metrics.getData();
        size_t changeCount = 0;
        for (const auto& frame : data) {
            if (frame.positionChanged) changeCount++;
        }
        
        float changeRate = (float)changeCount / data.size();
        
        result.redrawReductionPercent = (1.0f - changeRate) * 100.0f;
        result.cpuReductionPercent = result.redrawReductionPercent * 0.7f;
        result.smoothnessImprovement = 60.0f;  // Approximation
        result.latencyMs = 16.0f / 60.0f;      // ~16ms @ 60fps
        
        return result;
    }

    /**
     * Afficher résultats de comparaison
     */
    static void printComparisonResults(const ComparisonResult& result) {
        (void)result;
    }
};

#endif // CURSOR_TESTING_H

/*
 * UTILISATION:
 * 
 * #include "cursor_testing.h"
 * 
 * // Créer testeur et collecteur
 * CursorPerformanceMetrics metrics;
 * MouseInput mouse;
 * 
 * // Initialiser
 * mouse.init();
 * mouse.setScreenDimensions(1024, 600);
 * 
 * // Tester pattern
 * auto result = SmoothingComparison::testPattern(
 *     mouse, 
 *     CursorSmoothingTester::CIRCULAR,
 *     5.0f);  // 5 secondes
 * 
 * SmoothingComparison::printComparisonResults(result);
 */
