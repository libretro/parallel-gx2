#pragma once

namespace LatteDecompiler
{
	void _emitUniformVariables(LatteDecompilerShaderContext* decompilerContext, RendererAPI rendererType, LatteDecompilerOutputUniformOffsets& uniformOffsets)
	{
		LatteDecompilerShaderResourceMapping& resourceMapping = (rendererType == RendererAPI::Vulkan) ? decompilerContext->output->resourceMappingVK : decompilerContext->output->resourceMappingGL;

		if (rendererType == RendererAPI::Vulkan)
		{
			// for Vulkan uniform vars are in a uniform buffer
			if (decompilerContext->hasUniformVarBlock)
			{
				cemu_assert_debug(resourceMapping.uniformVarsBufferBindingPoint >= 0);
				decompilerContext->shaderSource->addFmt("layout(set = {}, binding = {}) uniform ufBlock" _CRLF "{{" _CRLF, (sint32)resourceMapping.setIndex, (sint32)resourceMapping.uniformVarsBufferBindingPoint);
			}
		}

		uint32 uniformCurrentOffset = 0;
		auto shader = decompilerContext->shader;
		auto shaderType = decompilerContext->shader->shaderType;
		auto shaderSrc = decompilerContext->shaderSource;
		if (decompilerContext->shader->uniformMode == LATTE_DECOMPILER_UNIFORM_MODE_REMAPPED)
		{
			// uniform registers or buffers are accessed statically with predictable offsets
			// this allows us to remap the used entries into a more compact array
			if (shaderType == LatteConst::ShaderType::Vertex)
				shaderSrc->addFmt("uniform ivec4 uf_remappedVS[{}];" _CRLF, (sint32)shader->list_remappedUniformEntries.size());
			else if (shaderType == LatteConst::ShaderType::Pixel)
				shaderSrc->addFmt("uniform ivec4 uf_remappedPS[{}];" _CRLF, (sint32)shader->list_remappedUniformEntries.size());
			else if (shaderType == LatteConst::ShaderType::Geometry)
				shaderSrc->addFmt("uniform ivec4 uf_remappedGS[{}];" _CRLF, (sint32)shader->list_remappedUniformEntries.size());
			else
				debugBreakpoint();
			uniformOffsets.offset_remapped = uniformCurrentOffset;
			uniformCurrentOffset += 16 * shader->list_remappedUniformEntries.size();
		}
		else if (decompilerContext->shader->uniformMode == LATTE_DECOMPILER_UNIFORM_MODE_FULL_CFILE)
		{
			uint32 cfileSize = decompilerContext->analyzer.uniformRegisterAccessTracker.DetermineSize(decompilerContext->shaderBaseHash, 256);
			// full or partial uniform register file has to be present
			if (shaderType == LatteConst::ShaderType::Vertex)
				shaderSrc->addFmt("uniform ivec4 uf_uniformRegisterVS[{}];" _CRLF, cfileSize);
			else if (shaderType == LatteConst::ShaderType::Pixel)
				shaderSrc->addFmt("uniform ivec4 uf_uniformRegisterPS[{}];" _CRLF, cfileSize);
			else if (shaderType == LatteConst::ShaderType::Geometry)
				shaderSrc->addFmt("uniform ivec4 uf_uniformRegisterGS[{}];" _CRLF, cfileSize);
			uniformOffsets.offset_uniformRegister = uniformCurrentOffset;
			uniformOffsets.count_uniformRegister = cfileSize;
			uniformCurrentOffset += 16 * cfileSize;
		}
		// special uniforms
		bool hasAnyViewportScaleDisabled =
			!decompilerContext->contextRegistersNew->PA_CL_VTE_CNTL.get_VPORT_X_SCALE_ENA() ||
			!decompilerContext->contextRegistersNew->PA_CL_VTE_CNTL.get_VPORT_Y_SCALE_ENA() ||
			!decompilerContext->contextRegistersNew->PA_CL_VTE_CNTL.get_VPORT_Z_SCALE_ENA();

		if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex && hasAnyViewportScaleDisabled)
		{
			// aka GX2 special state 0
			uniformCurrentOffset = (uniformCurrentOffset + 7)&~7;
			shaderSrc->add("uniform vec2 uf_windowSpaceToClipSpaceTransform;" _CRLF);
			uniformOffsets.offset_windowSpaceToClipSpaceTransform = uniformCurrentOffset;
			uniformCurrentOffset += 8;
		}
		bool alphaTestEnable = decompilerContext->contextRegistersNew->SX_ALPHA_TEST_CONTROL.get_ALPHA_TEST_ENABLE();
		if (decompilerContext->shaderType == LatteConst::ShaderType::Pixel && alphaTestEnable)
		{
			uniformCurrentOffset = (uniformCurrentOffset + 3)&~3;
			shaderSrc->add("uniform float uf_alphaTestRef;" _CRLF);
			uniformOffsets.offset_alphaTestRef = uniformCurrentOffset;
			uniformCurrentOffset += 4;
		}
		if (decompilerContext->analyzer.outputPointSize && decompilerContext->analyzer.writesPointSize == false)
		{
			if ((decompilerContext->shaderType == LatteConst::ShaderType::Vertex && !decompilerContext->options->usesGeometryShader) ||
				decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
			{
				uniformCurrentOffset = (uniformCurrentOffset + 3)&~3;
				shaderSrc->add("uniform float uf_pointSize;" _CRLF);
				uniformOffsets.offset_pointSize = uniformCurrentOffset;
				uniformCurrentOffset += 4;
			}
		}
		// define uf_fragCoordScale which holds the xy scale for render target resolution vs effective resolution
		bool compatNeedFragCoordScalePadding = false; // 2026-06-15 - uf_fragCoordScale is only emitted when accessed now. To keep compatible with old shader replacements we insert padding if its not the last element
		if (shader->shaderType == LatteConst::ShaderType::Pixel)
		{
			if (!decompilerContext->analyzer.hasFragCoordAccess)
			{
				// omit uf_fragCoordScale
				compatNeedFragCoordScalePadding = true;
			}
			else if (rendererType == RendererAPI::OpenGL)
			{
				uniformCurrentOffset = (uniformCurrentOffset + 7)&~7;
				shaderSrc->add("uniform vec2 uf_fragCoordScale;" _CRLF);
				uniformOffsets.offset_fragCoordScale = uniformCurrentOffset;
				uniformCurrentOffset += 8;
			}
			else
			{
				// in Vulkan uf_fragCoordScale stores the origin in zw
				uniformCurrentOffset = (uniformCurrentOffset + 15)&~15;
				shaderSrc->add("uniform vec4 uf_fragCoordScale;" _CRLF);
				uniformOffsets.offset_fragCoordScale = uniformCurrentOffset;
				uniformCurrentOffset += 16;
			}
		}
		// provide scale factor for every texture that is accessed via texel coordinates (texelFetch)
		for (sint32 t = 0; t < LATTE_NUM_MAX_TEX_UNITS; t++)
		{
			if (decompilerContext->analyzer.texUnitUsesTexelCoordinates.test(t) == false)
				continue;
			if (compatNeedFragCoordScalePadding)
			{
				if (rendererType == RendererAPI::OpenGL)
				{
					uniformCurrentOffset = (uniformCurrentOffset + 7)&~7;
					shaderSrc->add("uniform vec2 uf_fragCoordScaleCompatPadding;" _CRLF); uniformCurrentOffset += 8;
				}
				else
				{
					uniformCurrentOffset = (uniformCurrentOffset + 15)&~15;
					shaderSrc->add("uniform vec4 uf_fragCoordScaleCompatPadding;" _CRLF); uniformCurrentOffset += 16;
				}
				compatNeedFragCoordScalePadding = false;
			}
			uniformCurrentOffset = (uniformCurrentOffset + 7) & ~7;
			shaderSrc->addFmt("uniform vec2 uf_tex{}Scale;" _CRLF, t);
			uniformOffsets.offset_texScale[t] = uniformCurrentOffset;
			uniformCurrentOffset += 8;
		}
		// define uf_verticesPerInstance + uf_streamoutBufferBaseX
		if (decompilerContext->analyzer.useSSBOForStreamout &&
			(shader->shaderType == LatteConst::ShaderType::Vertex && decompilerContext->options->usesGeometryShader == false) ||
			(shader->shaderType == LatteConst::ShaderType::Geometry) )
		{
			// note - we dont need to handle compatNeedFragCoordScalePadding here because it's pixel shader only
			shaderSrc->add("uniform int uf_verticesPerInstance;" _CRLF);
			uniformOffsets.offset_verticesPerInstance = uniformCurrentOffset;
			uniformCurrentOffset += 4;
			for (uint32 i = 0; i < LATTE_NUM_STREAMOUT_BUFFER; i++)
			{
				if (decompilerContext->output->streamoutBufferWriteMask[i])
				{
					shaderSrc->addFmt("uniform int uf_streamoutBufferBase{};" _CRLF, i);
					uniformOffsets.offset_streamoutBufferBase[i] = uniformCurrentOffset;
					uniformCurrentOffset += 4;
				}
			}
		}

		// each sampled unit's swizzle (textureSwizzleInShader), last: what
		// comes before keeps its offset
		if (rendererType == RendererAPI::Vulkan && decompilerContext->options->textureSwizzleInShader)
		{
			for (sint32 t = 0; t < LATTE_NUM_MAX_TEX_UNITS; t++)
			{
				if (!decompilerContext->analyzer.texUnitSampled.test(t))
					continue;
				uniformCurrentOffset = (uniformCurrentOffset + 3) & ~3;
				shaderSrc->addFmt("uniform uint uf_tex{}Swizzle;" _CRLF, t);
				uniformOffsets.offset_texSwizzle[t] = uniformCurrentOffset;
				uniformCurrentOffset += 4;
			}
		}
		// each uniform buffer's offset in the cache, in vec4s
		// (uniformBuffersFromCache), after those
		if (rendererType == RendererAPI::Vulkan && decompilerContext->options->uniformBuffersFromCache &&
			decompilerContext->shader->uniformMode == LATTE_DECOMPILER_UNIFORM_MODE_FULL_CBANK)
		{
			for (uint32 i = 0; i < LATTE_NUM_MAX_UNIFORM_BUFFERS; i++)
			{
				if (!decompilerContext->analyzer.uniformBufferAccessTracker[i].HasAccess())
					continue;
				uniformCurrentOffset = (uniformCurrentOffset + 3) & ~3;
				shaderSrc->addFmt("uniform int uf_ubBase{};" _CRLF, i);
				uniformOffsets.offset_ubBase[i] = uniformCurrentOffset;
				uniformCurrentOffset += 4;
			}
		}

		// the draw's base vertex and instance (vertexIdsFromDrawStart), after those
		if (rendererType == RendererAPI::Vulkan && LatteDecompiler_UsesDrawBase(decompilerContext))
		{
			uniformCurrentOffset = (uniformCurrentOffset + 7) & ~7;
			shaderSrc->add("uniform ivec2 uf_drawBase;" _CRLF);
			uniformOffsets.offset_drawBase = uniformCurrentOffset;
			uniformCurrentOffset += 8;
		}

		uniformOffsets.offset_endOfBlock = uniformCurrentOffset;
		if (rendererType == RendererAPI::Vulkan)
		{
			if (decompilerContext->hasUniformVarBlock)
				shaderSrc->add("};" _CRLF); // end of push-constant block
		}
	}

	void _emitUniformBuffers(LatteDecompilerShaderContext* decompilerContext)
	{
		auto shaderSrc = decompilerContext->shaderSource;
		// uniform buffer definition
		if (decompilerContext->shader->uniformMode == LATTE_DECOMPILER_UNIFORM_MODE_FULL_CBANK)
		{
			for (uint32 i = 0; i < LATTE_NUM_MAX_UNIFORM_BUFFERS; i++)
			{
				if (!decompilerContext->analyzer.uniformBufferAccessTracker[i].HasAccess())
					continue;

				cemu_assert_debug(decompilerContext->output->resourceMappingGL.uniformBuffersBindingPoint[i] >= 0);
				cemu_assert_debug(decompilerContext->output->resourceMappingVK.uniformBuffersBindingPoint[i] >= 0);

				if (decompilerContext->options->uniformBuffersFromCache)
				{
					// the whole cache, read-only: indexed from uf_ubBase<N>
					shaderSrc->addFmt("layout(set = {}, binding = {}, std430) readonly buffer {}{}" _CRLF "{{" _CRLF "vec4 {}{}[];" _CRLF "}};" _CRLF _CRLF,
						(sint32)decompilerContext->output->resourceMappingVK.setIndex, (sint32)decompilerContext->output->resourceMappingVK.uniformBuffersBindingPoint[i],
						_getShaderUniformBlockInterfaceName(decompilerContext->shaderType), i, _getShaderUniformBlockVariableName(decompilerContext->shaderType), i);
					continue;
				}
				shaderSrc->addFmt("UNIFORM_BUFFER_LAYOUT({}, {}, {}) ", (sint32)decompilerContext->output->resourceMappingGL.uniformBuffersBindingPoint[i], (sint32)decompilerContext->output->resourceMappingVK.setIndex, (sint32)decompilerContext->output->resourceMappingVK.uniformBuffersBindingPoint[i]);

				shaderSrc->addFmt("uniform {}{}" _CRLF, _getShaderUniformBlockInterfaceName(decompilerContext->shaderType), i);
				shaderSrc->add("{" _CRLF);
				shaderSrc->addFmt("vec4 {}{}[{}];" _CRLF, _getShaderUniformBlockVariableName(decompilerContext->shaderType), i, decompilerContext->analyzer.uniformBufferAccessTracker[i].DetermineSize(decompilerContext->shaderBaseHash, LATTE_GLSL_DYNAMIC_UNIFORM_BLOCK_SIZE));
				shaderSrc->add("};" _CRLF _CRLF);
				shaderSrc->add(_CRLF);
			}
		}
		else if (decompilerContext->shader->uniformMode == LATTE_DECOMPILER_UNIFORM_MODE_REMAPPED)
		{
			// already generated in _emitUniformVariables
		}
		else if (decompilerContext->shader->uniformMode == LATTE_DECOMPILER_UNIFORM_MODE_FULL_CFILE)
		{
			// already generated in _emitUniformVariables
		}
		else if (decompilerContext->shader->uniformMode == LATTE_DECOMPILER_UNIFORM_MODE_NONE)
		{
			// no uniforms used
		}
		else
		{
			cemu_assert_debug(false);
		}
	}

	void _emitTextureDefinitions(LatteDecompilerShaderContext* shaderContext)
	{
		auto src = shaderContext->shaderSource;
		// texture sampler definition
		for (sint32 i = 0; i < LATTE_NUM_MAX_TEX_UNITS; i++)
		{
			if (!shaderContext->output->textureUnitMask[i])
				continue;

			src->addFmt("TEXTURE_LAYOUT({}, {}, {}) ", (sint32)shaderContext->output->resourceMappingGL.textureUnitToBindingPoint[i], (sint32)shaderContext->output->resourceMappingVK.setIndex, (sint32)shaderContext->output->resourceMappingVK.textureUnitToBindingPoint[i]);

			src->add("uniform ");
			if (shaderContext->shader->textureIsIntegerFormat[i])
			{
				// integer samplers
				if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_1D)
					src->add("usampler1D");
				else if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_2D || shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_2D_MSAA)
					src->add("usampler2D");
				else
					cemu_assert_unimplemented();
			}
			else if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_2D || shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_2D_MSAA)
				src->add("sampler2D");
			else if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_1D)
				src->add("sampler1D");
			else if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_2D_ARRAY)
				src->add("sampler2DArray");
			else if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_CUBEMAP)
				src->add("samplerCubeArray");
			else if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_3D)
				src->add("sampler3D");
			else if (shaderContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_1D)
			{
				cemu_assert_unimplemented();
				src->add("sampler2D");
			}
			else
			{
				cemu_assert_unimplemented();
			}
			if (shaderContext->shader->textureUsesDepthCompare[i])
				src->add("Shadow"); // shadow sampler

			src->addFmt(" {}{};", _getTextureUnitVariablePrefixName(shaderContext->shaderType), i);
			
			src->add(_CRLF);
			// compareLevelByFetch: the same texture through a plain sampler
			if (const char* call = _compareLevelByFetch(shaderContext, i))
			{
				src->addFmt("TEXTURE_LAYOUT({}, {}, {}) uniform {} {}{}_cmp;" _CRLF,
					(sint32)shaderContext->output->resourceMappingGL.textureUnitToBindingPoint[i], (sint32)shaderContext->output->resourceMappingVK.setIndex,
					(sint32)shaderContext->output->resourceMappingVK.textureUnitToBindingPoint[i],
					call[5] == '1' ? "sampler1D" : call[6] == 'A' ? "sampler2DArray" : "sampler2D",
					_getTextureUnitVariablePrefixName(shaderContext->shaderType), i);
			}
		}
	}

	void _emitAttributes(LatteDecompilerShaderContext* decompilerContext)
	{
		auto shaderSrc = decompilerContext->shaderSource;
		if (decompilerContext->shader->shaderType == LatteConst::ShaderType::Vertex)
		{
			// attribute inputs
			for (uint32 i = 0; i < LATTE_NUM_MAX_ATTRIBUTE_LOCATIONS; i++)
			{
				if (decompilerContext->analyzer.inputAttributSemanticMask[i])
				{
					cemu_assert_debug(decompilerContext->output->resourceMappingGL.attributeMapping[i] >= 0);
					cemu_assert_debug(decompilerContext->output->resourceMappingVK.attributeMapping[i] >= 0);
					cemu_assert_debug(decompilerContext->output->resourceMappingGL.attributeMapping[i] == decompilerContext->output->resourceMappingVK.attributeMapping[i]);

					shaderSrc->addFmt("ATTR_LAYOUT({}) in uvec4 attrDataSem{};" _CRLF, (sint32)decompilerContext->output->resourceMappingVK.attributeMapping[i], i);
				}
			}
		}
	}

	void _emitHeaderMacros(LatteDecompilerShaderContext* decompilerContext)
	{
		auto src = decompilerContext->shaderSource;
		// OpenGL/Vulkan ifdefs
		src->add("#ifdef VULKAN" _CRLF);
		// Vulkan defines
		src->add("#define ATTR_LAYOUT(__location) layout(location = __location)" _CRLF);
		src->add("#define UNIFORM_BUFFER_LAYOUT(__glLocation, __vkSet, __vkLocation) layout(set = __vkSet, binding = __vkLocation, std140)" _CRLF);
		src->add("#define TEXTURE_LAYOUT(__glLocation, __vkSet, __vkLocation) layout(set = __vkSet, binding = __vkLocation)" _CRLF);
		if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex || decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
		{
			if (LatteDecompiler_UsesDrawBase(decompilerContext))
			{
				// Direct3D's ids count from the draw's first vertex and instance
				src->add(D3D_UNIFORM_IDS);
			}
			else
			{
				src->add("#define gl_VertexID gl_VertexIndex" _CRLF);
				src->add("#define gl_InstanceID gl_InstanceIndex" _CRLF);
			}
			if (decompilerContext->analyzer.hasStreamoutWrite)
				src->add("#define XFB_BLOCK_LAYOUT(__bufferIndex, __stride, __location) layout(location = __location, xfb_buffer = __bufferIndex, xfb_stride = __stride, xfb_offset = 0)" _CRLF);

			if (decompilerContext->contextRegistersNew->PA_CL_CLIP_CNTL.get_DX_CLIP_SPACE_DEF())
			{
				src->add("#define SET_POSITION(_v) gl_Position = _v" _CRLF);
			}
			else
			{
				src->add("#define SET_POSITION(_v) gl_Position = _v; gl_Position.z = (gl_Position.z + gl_Position.w) / 2.0" _CRLF);
			}

			if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex || decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
			{
				if (decompilerContext->options->usesGeometryShader)
					src->add("#define V2G_LAYOUT layout(location = 0)" _CRLF);
			}
		}
		else if (decompilerContext->shaderType == LatteConst::ShaderType::Pixel && decompilerContext->analyzer.hasFragCoordAccess)
		{
			src->add("#define GET_FRAGCOORD() vec4(gl_FragCoord.xy*uf_fragCoordScale.xy,gl_FragCoord.z, 1.0/gl_FragCoord.w)" _CRLF);
		}
		if (decompilerContext->options->spirvInstrinsics.hasRoundingModeRTEFloat32)
		{
			src->add("#extension GL_EXT_spirv_intrinsics: enable" _CRLF);
			// 32 bit only: the device's shaderRoundingModeRTEFloat32 is what is
			// checked, the 16 and 64 bit modes would each need a feature of their
			// own. glslang kept only the last mode a stage declared, so the 64 bit
			// one, and never set it for 32 bit; rslc keeps every one.
			src->add("spirv_execution_mode(capabilities = [4467], extensions = [\"SPV_KHR_float_controls\"], 4462, 32);" _CRLF);
		}
		src->add("#else" _CRLF);
		// OpenGL defines
		src->add("#define ATTR_LAYOUT(__location) layout(location = __location)" _CRLF);
		src->add("#define UNIFORM_BUFFER_LAYOUT(__glLocation, __vkSet, __vkLocation) layout(binding = __glLocation, std140) " _CRLF);
		src->add("#define TEXTURE_LAYOUT(__glLocation, __vkSet, __vkLocation) layout(binding = __glLocation)" _CRLF);
		if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex || decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
		{
			if (decompilerContext->analyzer.hasStreamoutWrite)
				src->add("#define XFB_BLOCK_LAYOUT(__bufferIndex, __stride, __location) layout(xfb_buffer = __bufferIndex, xfb_stride = __stride)" _CRLF);

			src->add("#define SET_POSITION(_v) gl_Position = _v\r\n");
			if (decompilerContext->options->usesGeometryShader)
				src->add("#define V2G_LAYOUT" _CRLF);
		}
		else if (decompilerContext->shaderType == LatteConst::ShaderType::Pixel && decompilerContext->analyzer.hasFragCoordAccess)
		{
			src->add("#define GET_FRAGCOORD() vec4(gl_FragCoord.xy*uf_fragCoordScale,gl_FragCoord.zw)" _CRLF);
		}
		src->add("#endif" _CRLF);

		// geometry shader input/output primitive info
		if (decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
		{
			auto drawPrimitiveMode = decompilerContext->contextRegistersNew->VGT_PRIMITIVE_TYPE.get_PRIMITIVE_MODE();
			const char* gsInputPrimitive = "";
			if (drawPrimitiveMode == Latte::LATTE_VGT_PRIMITIVE_TYPE::E_PRIMITIVE_TYPE::POINTS)
				gsInputPrimitive = "points";
			else if (drawPrimitiveMode == Latte::LATTE_VGT_PRIMITIVE_TYPE::E_PRIMITIVE_TYPE::TRIANGLES)
				gsInputPrimitive = "triangles";
			else if (drawPrimitiveMode == Latte::LATTE_VGT_PRIMITIVE_TYPE::E_PRIMITIVE_TYPE::LINE_STRIP)
				gsInputPrimitive = "lines_adjacency";
			else
			{
				debug_printf("drawPrimitiveMode %d\n", drawPrimitiveMode);
				cemu_assert_debug(false);
			}
			// note: The input primitive type is not stored with the geometry shader object (and registers). Therefore we have to rely on whatever primitive mode was set for the draw call.
			src->addFmt("layout({}) in;" _CRLF, gsInputPrimitive);

			uint32 gsOutPrimType = decompilerContext->contextRegisters[mmVGT_GS_OUT_PRIM_TYPE];
			uint32 bytesPerVertex = decompilerContext->contextRegisters[mmSQ_GS_VERT_ITEMSIZE] * 4;
			
			uint32 maxVerticesInGS = ((decompilerContext->contextRegisters[mmSQ_GSVS_RING_ITEMSIZE] & 0x7FFF) * 4) / bytesPerVertex;

			if (!decompilerContext->analyzer.hasLoops && decompilerContext->analyzer.numEmitVertex < maxVerticesInGS)
				maxVerticesInGS = decompilerContext->analyzer.numEmitVertex;

			src->add("layout (");
			if (gsOutPrimType == 0)
				src->add("points");
			else if (gsOutPrimType == 1)
				src->add("line_strip");
			else if (gsOutPrimType == 2)
				src->add("triangle_strip");
			else
			{
				cemu_assert_debug(false);
			}
			src->addFmt(", max_vertices={}) out;" _CRLF, (sint32)maxVerticesInGS);
		}
	}

	void _emitVSExports(LatteDecompilerShaderContext* shaderContext)
	{
#ifdef __ANDROID__
		std::array<bool, 32> activePassParams{};
#endif
		auto* src = shaderContext->shaderSource;
		LatteShaderPSInputTable* psInputTable = LatteSHRC_GetPSInputTable();
		auto parameterMask = shaderContext->shader->outputParameterMask;
		for (uint32 i = 0; i < 32; i++)
		{
			if ((parameterMask&(1 << i)) == 0)
				continue;
			uint32 vsSemanticId = _getVertexShaderOutParamSemanticId(shaderContext->contextRegisters, i);
			if (vsSemanticId > LATTE_ANALYZER_IMPORT_INDEX_PARAM_MAX)
				continue;
			// get import based on semanticId
			sint32 psInputIndex = -1;
			for (sint32 f = 0; f < psInputTable->count; f++)
			{
				if (psInputTable->import[f].semanticId == vsSemanticId)
				{
					psInputIndex = f;
					break;
				}
			}
			if (psInputIndex == -1)
				continue; // no ps input

#ifdef __ANDROID__
			activePassParams.at(psInputIndex) = true;
#endif
			src->addFmt("layout(location = {}) ", psInputIndex);
			if (psInputTable->import[psInputIndex].isFlat)
				src->add("flat ");
			if (psInputTable->import[psInputIndex].isNoPerspective)
				src->add("noperspective ");
			src->add("out");
			src->addFmt(" vec4 passParameterSem{};" _CRLF, psInputTable->import[psInputIndex].semanticId);
		}
#ifdef __ANDROID__
		// Every output location written, the unused ones with zero, as the
		// Android ports of Cemu do: Qualcomm's driver fails to create a pipeline
		// whose vertex shader leaves a location unwritten - a streamout-only
		// vertex shader leaves them all - with VK_ERROR_UNKNOWN (#29)
		for (uint32 i = 0; i < 32; i++)
		{
			if (!activePassParams[i])
				src->addFmt("layout(location = {0}) out vec4 dummyPassParameterSem{0};" _CRLF, i);
		}
		src->add("void dummyPassParamInit() {" _CRLF);
		for (uint32 i = 0; i < 32; i++)
		{
			if (!activePassParams[i])
				src->addFmt("dummyPassParameterSem{} = vec4(0.0, 0.0, 0.0, 0.0);" _CRLF, i);
		}
		src->add("}" _CRLF);
#endif
	}

	void _emitPSImports(LatteDecompilerShaderContext* shaderContext)
	{
		auto* src = shaderContext->shaderSource;
		LatteShaderPSInputTable* psInputTable = LatteSHRC_GetPSInputTable();
		for (sint32 i = 0; i < psInputTable->count; i++)
		{
			if (psInputTable->import[i].semanticId > LATTE_ANALYZER_IMPORT_INDEX_PARAM_MAX)
				continue;
			src->addFmt("layout(location = {}) ", i);
			if (psInputTable->import[i].isFlat)
				src->add("flat ");
			if (psInputTable->import[i].isNoPerspective)
				src->add("noperspective ");
			src->add("in");
			src->addFmt(" vec4 passParameterSem{};" _CRLF, psInputTable->import[i].semanticId);
		}
	}

	void _emitMisc(LatteDecompilerShaderContext* decompilerContext)
	{
		auto src = decompilerContext->shaderSource;
		// per-vertex output (VS or GS)
		if ((decompilerContext->shaderType == LatteConst::ShaderType::Vertex && !decompilerContext->options->usesGeometryShader) ||
			(decompilerContext->shaderType == LatteConst::ShaderType::Geometry))
		{
			// (Direct3D's points: their size to the renderer's geometry stage)
			const bool sizeOut = decompilerContext->options->pointsByGeometry &&
				decompilerContext->shaderType == LatteConst::ShaderType::Vertex && decompilerContext->analyzer.outputPointSize;
			src->add("out gl_PerVertex" _CRLF);
			src->add("{" _CRLF);
			src->add("	vec4 gl_Position;" _CRLF);
			if (decompilerContext->analyzer.outputPointSize && !sizeOut)
				src->add("	float gl_PointSize;" _CRLF);
			src->add("};" _CRLF);
			if (sizeOut)
				src->addFmt("layout(location = {}) out float _pointSize;" _CRLF "#define gl_PointSize _pointSize" _CRLF, POINTS_GS_LOCATION);
		}
		// Direct3D's point coordinate: the renderer's geometry stage's, where
		// it draws the points (POINTS_GS_LOCATION)
		if (decompilerContext->options->pointsByGeometry && LatteDecompiler_UsesPointCoord(decompilerContext))
		{
			if (!decompilerContext->options->usesGeometryShader && LatteDecompiler_PointsRasterized(decompilerContext))
				src->addFmt("layout(location = {}) in vec2 _pointCoord;" _CRLF "#define gl_PointCoord _pointCoord" _CRLF, POINTS_GS_LOCATION);
			else
				src->add("#define gl_PointCoord vec2(0.5)" _CRLF);
		}
		// varyings (variables passed from vertex to pixel shader, only if geometry stage is disabled
		if (decompilerContext->options->usesGeometryShader == false)
		{
			if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex)
			{
				_emitVSExports(decompilerContext);
			}
			else if (decompilerContext->shaderType == LatteConst::ShaderType::Pixel)
			{
				_emitPSImports(decompilerContext);
			}
		}
		else
		{
			if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex || decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
			{
				// parameters shared between vertex shader and geometry shader
				src->add("V2G_LAYOUT ");

				if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex)
					src->add("out Vertex" _CRLF);
				else if (decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
					src->add("in Vertex" _CRLF);
				src->add("{" _CRLF);
				uint32 ringParameterCountVS2GS = 0;
				if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex)
				{
					ringParameterCountVS2GS = decompilerContext->shader->ringParameterCount;
				}
				else
				{
					ringParameterCountVS2GS = decompilerContext->shader->ringParameterCountFromPrevStage;
				}
				for (uint32 f = 0; f < ringParameterCountVS2GS; f++)
					src->addFmt(" ivec4 passV2GParameter{};" _CRLF, f);
				if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex)
					src->add("}v2g;" _CRLF);
				else if (decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
					src->add("}v2g[];" _CRLF);
			}
			if (decompilerContext->shaderType == LatteConst::ShaderType::Geometry)
			{
				// parameters shared between geometry and pixel shader
				uint32 ringItemSize = decompilerContext->contextRegisters[mmSQ_GSVS_RING_ITEMSIZE] & 0x7FFF;
				if ((ringItemSize & 0xF) != 0)
					debugBreakpoint();
				if (((decompilerContext->contextRegisters[mmSQ_GSVS_RING_ITEMSIZE] & 0x7FFF) & 0xF) != 0)
					debugBreakpoint();

				for (sint32 p = 0; p < decompilerContext->parsedGSCopyShader->numParam; p++)
				{
					if (decompilerContext->parsedGSCopyShader->paramMapping[p].exportType != 2)
						continue;
					src->addFmt("layout(location = {}) out vec4 passG2PParameter{};" _CRLF, decompilerContext->parsedGSCopyShader->paramMapping[p].exportParam & 0x7F, (sint32)decompilerContext->parsedGSCopyShader->paramMapping[p].exportParam);
				}
			}
			else if (decompilerContext->shaderType == LatteConst::ShaderType::Pixel)
			{
				// pixel shader with geometry shader
				LatteShaderPSInputTable* psInputTable = LatteSHRC_GetPSInputTable();
				for (sint32 i = 0; i < psInputTable->count; i++)
				{
					if (psInputTable->import[i].semanticId > LATTE_ANALYZER_IMPORT_INDEX_PARAM_MAX)
						continue;
					uint32 location = psInputTable->import[i].semanticId & 0x7F; // todo - the range above 128 has special meaning?

					src->addFmt("layout(location = {}) ", location);
					if (psInputTable->import[i].isFlat)
						src->add("flat ");
					if (psInputTable->import[i].isNoPerspective)
						src->add("noperspective ");
					if (decompilerContext->shaderType == LatteConst::ShaderType::Vertex)
						src->add("out");
					else if (decompilerContext->shaderType == LatteConst::ShaderType::Pixel)
						src->add("in");
					else
						debugBreakpoint();

					src->addFmt(" vec4 passG2PParameter{};" _CRLF, (sint32)location);
				}
			}
		}
		// output defines
		if (decompilerContext->shaderType == LatteConst::ShaderType::Pixel)
		{
			// generate pixel outputs for pixel shader
			for (uint32 i = 0; i < LATTE_NUM_COLOR_TARGET; i++)
			{
				if ((decompilerContext->shader->pixelColorOutputMask&(1 << i)) != 0)
				{
					src->addFmt("layout(location = {}) out vec4 passPixelColor{};" _CRLF, i, i);
				}
			}
		}
		// streamout buffer (transform feedback)
		if ((decompilerContext->shaderType == LatteConst::ShaderType::Vertex || decompilerContext->shaderType == LatteConst::ShaderType::Geometry) && decompilerContext->analyzer.hasStreamoutEnable)
		{
			if (decompilerContext->options->useTFViaSSBO)
			{
				if (decompilerContext->analyzer.useSSBOForStreamout && decompilerContext->analyzer.hasStreamoutWrite)
				{
					src->addFmt("layout(set = {}, binding = {}) buffer StreamoutBuffer" _CRLF, decompilerContext->output->resourceMappingVK.setIndex, decompilerContext->output->resourceMappingVK.getTFStorageBufferBindingPoint());
					src->add("{" _CRLF);
					src->add("int sb_buffer[];" _CRLF);
					src->add("};" _CRLF);
				}
			}
			else
			{
				sint32 locationOffset = 0; // glslang wants a location for xfb outputs
				for (uint32 i = 0; i < LATTE_NUM_STREAMOUT_BUFFER; i++)
				{
					if (!decompilerContext->output->streamoutBufferWriteMask[i])
						continue;
					uint32 bufferStride = decompilerContext->output->streamoutBufferStride[i];
					src->addFmt("XFB_BLOCK_LAYOUT({}, {}, {}) out XfbBlock{} " _CRLF, i, bufferStride, locationOffset, i);
					src->add("{" _CRLF);
					src->addFmt("layout(xfb_buffer = {}, xfb_offset = 0) int sb{}[{}];" _CRLF, i, i, decompilerContext->output->streamoutBufferStride[i] / 4);
					src->add("};" _CRLF);
					locationOffset += (decompilerContext->output->streamoutBufferStride[i] / 4);
				}
			}
		}
	}

	void emitHeader(LatteDecompilerShaderContext* decompilerContext)
	{
		const bool dump_shaders_enabled = ActiveSettings::DumpShadersEnabled();
		if(dump_shaders_enabled)
			decompilerContext->shaderSource->add("// start of shader inputs/outputs, predetermined by Cemu. Do not touch" _CRLF);
		// macros
		_emitHeaderMacros(decompilerContext);
		// uniform variables
		decompilerContext->shaderSource->add("#ifdef VULKAN" _CRLF);
		_emitUniformVariables(decompilerContext, RendererAPI::Vulkan, decompilerContext->output->uniformOffsetsVK);
		decompilerContext->shaderSource->add("#else" _CRLF);
		_emitUniformVariables(decompilerContext, RendererAPI::OpenGL, decompilerContext->output->uniformOffsetsGL);
		decompilerContext->shaderSource->add("#endif" _CRLF);
		// uniform buffers
		_emitUniformBuffers(decompilerContext);
		// textures
		_emitTextureDefinitions(decompilerContext);
		if (decompilerContext->options->textureSwizzleInShader && decompilerContext->analyzer.texUnitSampled.any())
		{
			// a unit's swizzle (uf_tex<N>Swizzle): three bits a channel, 0 to 3
			// a channel, 5 one, anything else zero, as a Vulkan view has it
			decompilerContext->shaderSource->add(
				"float _swzSel(vec4 v, uint c) { return c == 0u ? v.x : c == 1u ? v.y : c == 2u ? v.z : c == 3u ? v.w : c == 5u ? 1.0 : 0.0; }" _CRLF
				"vec4 _swzF(vec4 v, uint s) { return vec4(_swzSel(v, s & 7u), _swzSel(v, (s >> 3u) & 7u), _swzSel(v, (s >> 6u) & 7u), _swzSel(v, (s >> 9u) & 7u)); }" _CRLF
				"uint _swzSelU(uvec4 v, uint c) { return c == 0u ? v.x : c == 1u ? v.y : c == 2u ? v.z : c == 3u ? v.w : c == 5u ? 1u : 0u; }" _CRLF
				"uvec4 _swzU(uvec4 v, uint s) { return uvec4(_swzSelU(v, s & 7u), _swzSelU(v, (s >> 3u) & 7u), _swzSelU(v, (s >> 6u) & 7u), _swzSelU(v, (s >> 9u) & 7u)); }" _CRLF
				// a comparison's result is red, with green and blue zero and alpha one
				"float _swzC(float r, uint s) { return _swzSel(vec4(r, 0.0, 0.0, 1.0), s & 7u); }" _CRLF);
			// a compared lookup at a level made of fetches (compareLevelByFetch)
			unsigned cmpDims = 0;
			for (sint32 i = 0; i < LATTE_NUM_MAX_TEX_UNITS; i++)
			{
				if (!decompilerContext->output->textureUnitMask[i])
					continue;
				if (const char* call = _compareLevelByFetch(decompilerContext, i))
					cmpDims |= call[5] == '1' ? D3D_COMPARE_LEVEL_1D : call[6] == 'A' ? D3D_COMPARE_LEVEL_2D_ARRAY : D3D_COMPARE_LEVEL_2D;
			}
			if (cmpDims)
			{
				char cmpSource[8192];
				if (d3d_uniform_compare_level_source(cmpSource, sizeof(cmpSource), cmpDims))
					decompilerContext->shaderSource->add(cmpSource);
			}
			// Direct3D samples no integer texture: the texel a point sample
			// would take, wrapped by the unit's clamp modes (uf_tex<N>Swizzle
			// bits 12 to 14 across, 15 to 17 down: 0 repeat, 1 mirror, 3/5/7
			// mirrored once, else to the edge). One name a dimension and
			// kind, rslc picking no overload
			bool intTex = false, intTex1D = false;
			for (sint32 i = 0; i < LATTE_NUM_MAX_TEX_UNITS; i++)
			{
				const bool isInt = decompilerContext->output->textureUnitMask[i] && decompilerContext->shader->textureIsIntegerFormat[i];
				if (isInt && decompilerContext->shader->textureUnitDim[i] == Latte::E_DIM::DIM_1D)
					intTex1D = true;
				else if (isInt)
					intTex = true;
			}
			if (intTex || intTex1D)
				decompilerContext->shaderSource->add(
					"int _iwrap(float c, int o, int n, uint m) { if (m == 1u) { float f = fract(c * 0.5 + float(o) / float(2 * n)) * 2.0; return clamp(int(floor((f > 1.0 ? 2.0 - f : f) * float(n))), 0, n - 1); }"
					" int i = int(floor(c * float(n))) + o; if (m == 0u) return ((i % n) + n) % n; if ((m & 1u) != 0u) return min(i < 0 ? -1 - i : i, n - 1); return clamp(i, 0, n - 1); }" _CRLF);
			if (intTex)
				decompilerContext->shaderSource->add(
					"uvec4 _i2textureLodOffset(usampler2D t, vec2 c, float l, ivec2 o, uint w) { int m = int(l); ivec2 s = textureSize(t, m);"
					" return texelFetch(t, ivec2(_iwrap(c.x, o.x, s.x, (w >> 12u) & 7u), _iwrap(c.y, o.y, s.y, (w >> 15u) & 7u)), m); }" _CRLF
					"uvec4 _i2textureLod(usampler2D t, vec2 c, float l, uint w) { return _i2textureLodOffset(t, c, l, ivec2(0), w); }" _CRLF
					"uvec4 _i2texture(usampler2D t, vec2 c, uint w) { return _i2textureLodOffset(t, c, 0.0, ivec2(0), w); }" _CRLF
					"uvec4 _i2btexture(usampler2D t, vec2 c, float b, uint w) { return _i2textureLodOffset(t, c, 0.0, ivec2(0), w); }" _CRLF
					"uvec4 _i2textureOffset(usampler2D t, vec2 c, ivec2 o, uint w) { return _i2textureLodOffset(t, c, 0.0, o, w); }" _CRLF
					"uvec4 _i2btextureOffset(usampler2D t, vec2 c, ivec2 o, float b, uint w) { return _i2textureLodOffset(t, c, 0.0, o, w); }" _CRLF
					"uvec4 _i2textureGrad(usampler2D t, vec2 c, vec2 h, vec2 v, uint w) { return _i2textureLodOffset(t, c, 0.0, ivec2(0), w); }" _CRLF
					"uvec4 _i2textureGradOffset(usampler2D t, vec2 c, vec2 h, vec2 v, ivec2 o, uint w) { return _i2textureLodOffset(t, c, 0.0, o, w); }" _CRLF);
			if (intTex1D)
				decompilerContext->shaderSource->add(
					"uvec4 _i1textureLodOffset(usampler1D t, float c, float l, int o, uint w) { int m = int(l); int s = textureSize(t, m);"
					" return texelFetch(t, _iwrap(c, o, s, (w >> 12u) & 7u), m); }" _CRLF
					"uvec4 _i1textureLod(usampler1D t, float c, float l, uint w) { return _i1textureLodOffset(t, c, l, 0, w); }" _CRLF
					"uvec4 _i1texture(usampler1D t, float c, uint w) { return _i1textureLodOffset(t, c, 0.0, 0, w); }" _CRLF
					"uvec4 _i1btexture(usampler1D t, float c, float b, uint w) { return _i1textureLodOffset(t, c, 0.0, 0, w); }" _CRLF
					"uvec4 _i1textureOffset(usampler1D t, float c, int o, uint w) { return _i1textureLodOffset(t, c, 0.0, o, w); }" _CRLF
					"uvec4 _i1btextureOffset(usampler1D t, float c, int o, float b, uint w) { return _i1textureLodOffset(t, c, 0.0, o, w); }" _CRLF
					"uvec4 _i1textureGrad(usampler1D t, float c, float h, float v, uint w) { return _i1textureLodOffset(t, c, 0.0, 0, w); }" _CRLF
					"uvec4 _i1textureGradOffset(usampler1D t, float c, float h, float v, int o, uint w) { return _i1textureLodOffset(t, c, 0.0, o, w); }" _CRLF);
		}
		// attributes
		_emitAttributes(decompilerContext);
		// misc stuff
		_emitMisc(decompilerContext);

		if (dump_shaders_enabled)
			decompilerContext->shaderSource->add("// end of shader inputs/outputs" _CRLF);
	}
}
