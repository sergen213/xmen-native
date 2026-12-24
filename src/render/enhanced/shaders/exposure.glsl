layout(XMN_SSBO(1), std430) EXPOSURE_ACCESS buffer Exposure { float adapted; float measured; float spare0, spare1; } exposure; // stops; log2 of the average light
