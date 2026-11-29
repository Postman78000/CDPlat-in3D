#pragma once

#include <memory>
#include <string>
#include <vector>

class IDisplayBackend {
public:
    virtual ~IDisplayBackend() = default;
    virtual bool init(int preferredWidth, int preferredHeight) = 0;
    virtual void close() = 0;
    virtual void clear() = 0;
    virtual void update() = 0;
    virtual bool isValid() const = 0;
    virtual void blit(const std::vector<unsigned char>& buffer, int src_w, int src_h, int dest_x = 0, int dest_y = 0) = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual const char* name() const = 0;
};

class DisplayBackend {
public:
    int width{0};
    int height{0};

    DisplayBackend();
    ~DisplayBackend();

    bool init(int preferredWidth = 1024, int preferredHeight = 600);
    void close();
    void clear();
    void update();
    bool isValid() const;
    void blit(const std::vector<unsigned char>& buffer, int src_w, int src_h, int dest_x = 0, int dest_y = 0);
    const char* backendName() const;

private:
    std::unique_ptr<IDisplayBackend> impl_;
    void syncDimensions();
};
