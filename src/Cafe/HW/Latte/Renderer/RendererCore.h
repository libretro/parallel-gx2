#pragma once

#include "Cafe/HW/Latte/Core/LatteRingBuffer.h"
#include "Cafe/HW/Latte/Core/Latte.h"

void LatteDraw_handleSpecialState8_clearAsDepth();

class LatteShaderPSInputTable;
void rectsEmulationGS_outputSingleVertex(std::string& gsSrc, LatteDecompilerShader* vertexShader, LatteShaderPSInputTable* psInputTable, sint32 vIdx);
void rectsEmulationGS_outputGeneratedVertex(std::string& gsSrc, LatteDecompilerShader* vertexShader, LatteShaderPSInputTable* psInputTable, const char* variant);
// the rect emulation geometry shader's GLSL for a vertex shader and the
// pixel shader inputs of a register state, written into gsSrc (emptied first)
void rectsEmulationGS_writeSource(std::string& gsSrc, LatteDecompilerShader* vertexShader, const LatteContextRegister& latteRegister);
void rectsEmulationGS_outputVerticesCode(std::string& gsSrc, LatteDecompilerShader* vertexShader, LatteShaderPSInputTable* psInputTable, sint32 p0, sint32 p1, sint32 p2, sint32 p3, const char* variant, const LatteContextRegister& latteRegister);
// the point emulation geometry stage's GLSL (points_gs.h) for a vertex
// shader and the pixel shader inputs of a register state, drawn into a
// viewport of width x height pixels, written into gsSrc
void pointsEmulationGS_writeSource(std::string& gsSrc, LatteDecompilerShader* vertexShader, const LatteContextRegister& latteRegister,
	float width, float height);
