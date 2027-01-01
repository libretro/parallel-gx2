#include "Common/precompiled.h"
#include "GX2_State.h"
#include "GX2_Command.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/gx2/gx2_regs.h"
#include "Cafe/OS/libs/gx2/gx2_stw.h"

namespace GX2
{
	using namespace Latte;

	// the words of gx2_stw.c into the command buffer
	static void _GX2SubmitStateWords(const uint32* words, uint32 count)
	{
		GX2ReserveCmdSpace(count);
		for (uint32 i = 0; i < count; i++)
			gx2WriteGather_submitU32AsBE(words[i]);
	}

	// the registers' words in C (gx2_regs.c); a register of a raw word
	template<typename T>
	static T Raw(uint32 v)
	{
		static_assert(sizeof(T) == sizeof(uint32), "a register is a word");
		T r{};
		memcpy(&r, &v, sizeof(r));
		return r;
	}

	void GX2InitAlphaTestReg(GX2AlphaTestReg* reg, uint32 alphaTestEnable, GX2_ALPHAFUNC alphaFunc, float alphaRef)
	{
		if (!reg)
			return;
		uint32_t w[2];
		gx2reg_alpha_test(w, alphaTestEnable, (uint32)alphaFunc, alphaRef);
		reg->regAlphaTestControl = Raw<Latte::LATTE_SX_ALPHA_TEST_CONTROL>(w[0]);
		reg->regAlphaTestRef = Raw<Latte::LATTE_SX_ALPHA_REF>(w[1]);
	}

	void GX2SetAlphaTestReg(GX2AlphaTestReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_ALPHA_TEST, (const uint8_t*)reg));
	}

	void GX2SetAlphaTest(uint32 alphaTestEnable, GX2_ALPHAFUNC alphaFunc, float alphaRef)
	{
		GX2AlphaTestReg tmpReg;
		GX2InitAlphaTestReg(&tmpReg, alphaTestEnable, alphaFunc, alphaRef);
		GX2SetAlphaTestReg(&tmpReg);
	}

	void GX2InitColorControlReg(GX2ColorControlReg* reg, GX2_LOGICOP logicOp, uint32 blendMask, uint32 multiwriteEnable, uint32 colorBufferEnable)
	{
		if (reg)
			reg->reg = Raw<Latte::LATTE_CB_COLOR_CONTROL>(gx2reg_color_control((uint32)logicOp, blendMask, multiwriteEnable, colorBufferEnable));
	}

	void GX2SetColorControlReg(GX2ColorControlReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_COLOR_CONTROL, (const uint8_t*)reg));
	}

	void GX2SetColorControl(GX2_LOGICOP logicOp, uint32 blendMask, uint32 multiwriteEnable, uint32 colorBufferEnable)
	{
		GX2ColorControlReg colorControlReg;
		GX2InitColorControlReg(&colorControlReg, logicOp, blendMask, multiwriteEnable, colorBufferEnable);
		GX2SetColorControlReg(&colorControlReg);
	}


	void GX2InitPolygonControlReg(GX2PolygonControlReg* reg,
		Latte::LATTE_PA_SU_SC_MODE_CNTL::E_FRONTFACE frontFace,
		uint32 cullFront,
		uint32 cullBack,
		Latte::LATTE_PA_SU_SC_MODE_CNTL::E_POLYGONMODE usePolygonMode,
		Latte::LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE polyModeFront,
		Latte::LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE polyModeBack,
		uint32 polygonOffsetFrontEnable,
		uint32 polygonOffsetBackEnable,
		uint32 paraOffsetEnable)
	{
		if (reg)
			reg->reg = Raw<Latte::LATTE_PA_SU_SC_MODE_CNTL>(gx2reg_polygon_control((uint32)frontFace, cullFront, cullBack, (uint32)usePolygonMode,
				(uint32)polyModeFront, (uint32)polyModeBack, polygonOffsetFrontEnable, polygonOffsetBackEnable, paraOffsetEnable));
	}

	void GX2SetPolygonControlReg(GX2PolygonControlReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_POLYGON_CONTROL, (const uint8_t*)reg));
	}

	void GX2SetPolygonControl(Latte::LATTE_PA_SU_SC_MODE_CNTL::E_FRONTFACE frontFace,
		uint32 cullFront,
		uint32 cullBack,
		Latte::LATTE_PA_SU_SC_MODE_CNTL::E_POLYGONMODE usePolygonMode,
		Latte::LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE polyModeFront,
		Latte::LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE polyModeBack,
		uint32 polygonOffsetFrontEnable,
		uint32 polygonOffsetBackEnable,
		uint32 paraOffsetEnable)
	{
		GX2PolygonControlReg reg{};
		GX2InitPolygonControlReg(&reg, frontFace, cullFront, cullBack, usePolygonMode, polyModeFront, polyModeBack, polygonOffsetFrontEnable, polygonOffsetBackEnable, paraOffsetEnable);
		GX2SetPolygonControlReg(&reg);
	}

	void GX2SetCullOnlyControl(Latte::LATTE_PA_SU_SC_MODE_CNTL::E_FRONTFACE frontFace, uint32 cullFront, uint32 cullBack)
	{
		GX2PolygonControlReg reg{};
		GX2InitPolygonControlReg(&reg, frontFace, cullFront, cullBack, Latte::LATTE_PA_SU_SC_MODE_CNTL::E_POLYGONMODE::UKN0, Latte::LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE::POINTS, Latte::LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE::POINTS, 0, 0, 0);
		GX2SetPolygonControlReg(&reg);
	}

	void GX2InitPolygonOffsetReg(GX2PolygonOffsetReg* reg, float frontOffset, float frontScale, float backOffset, float backScale, float clampOffset)
	{
		if (!reg)
			return;
		uint32_t w[5];
		gx2reg_polygon_offset(w, frontOffset, frontScale, backOffset, backScale, clampOffset);
		reg->regFrontScale = Raw<Latte::LATTE_PA_SU_POLY_OFFSET_FRONT_SCALE>(w[0]);
		reg->regFrontOffset = Raw<Latte::LATTE_PA_SU_POLY_OFFSET_FRONT_OFFSET>(w[1]);
		reg->regBackScale = Raw<Latte::LATTE_PA_SU_POLY_OFFSET_BACK_SCALE>(w[2]);
		reg->regBackOffset = Raw<Latte::LATTE_PA_SU_POLY_OFFSET_BACK_OFFSET>(w[3]);
		reg->regClamp = Raw<Latte::LATTE_PA_SU_POLY_OFFSET_CLAMP>(w[4]);
	}

	void GX2SetPolygonOffsetReg(GX2PolygonOffsetReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_POLYGON_OFFSET, (const uint8_t*)reg));
	}

	void GX2SetPolygonOffset(float frontOffset, float frontScale, float backOffset, float backScale, float clampOffset)
	{
		GX2PolygonOffsetReg tmpReg;
		GX2InitPolygonOffsetReg(&tmpReg, frontOffset, frontScale, backOffset, backScale, clampOffset);
		GX2SetPolygonOffsetReg(&tmpReg);
	}

	void GX2SetRasterizerClipControlEx(bool enableRasterizer, bool enableZClip, bool enableHalfZ)
	{
		// Smash enables half space clipping during streamout draws and shadowing and leaves it on until the next
		// GX2SetRasterizerClipControl: without an unclamped depth range (on OpenGL only Nvidia's glDepthRangedNV)
		// some things draw at the wrong depth; a title workaround for it stays out
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_ctx_words(words, Latte::REGADDR::PA_CL_CLIP_CNTL, gx2reg_clip_control(enableRasterizer, enableZClip, enableHalfZ)));
	}

	void GX2SetRasterizerClipControl(bool enableRasterizer, bool enableZClip)
	{
		GX2SetRasterizerClipControlEx(enableRasterizer, enableZClip, false);
	}

	void GX2SetRasterizerClipControlHalfZ(bool enableRasterizer, bool enableZClip, bool enableHalfZ)
	{
		GX2SetRasterizerClipControlEx(enableRasterizer, enableZClip, enableHalfZ);
	}

	void GX2InitViewportReg(GX2ViewportReg* viewportReg, float x, float y, float width, float height, float nearZ, float farZ)
	{
		// todo: set clipping registers and zMin/zMax registers
		if (!viewportReg)
			return;
		uint32_t w[6];
		gx2reg_viewport(w, x, y, width, height, nearZ, farZ);
		viewportReg->xScale = Raw<Latte::LATTE_PA_CL_VPORT_XSCALE>(w[0]);
		viewportReg->xOffset = Raw<Latte::LATTE_PA_CL_VPORT_XOFFSET>(w[1]);
		viewportReg->yScale = Raw<Latte::LATTE_PA_CL_VPORT_YSCALE>(w[2]);
		viewportReg->yOffset = Raw<Latte::LATTE_PA_CL_VPORT_YOFFSET>(w[3]);
		viewportReg->zScale = Raw<Latte::LATTE_PA_CL_VPORT_ZSCALE>(w[4]);
		viewportReg->zOffset = Raw<Latte::LATTE_PA_CL_VPORT_ZOFFSET>(w[5]);
	}

	void GX2SetViewportReg(GX2ViewportReg* viewportReg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_VIEWPORT, (const uint8_t*)viewportReg));
	}

	void GX2SetViewport(float x, float y, float width, float height, float nearZ, float farZ)
	{
		GX2ViewportReg viewportReg;
		GX2InitViewportReg(&viewportReg, x, y, width, height, nearZ, farZ);
		GX2SetViewportReg(&viewportReg);
	}

	void GX2InitScissorReg(GX2ScissorReg* scissorReg, uint32 x, uint32 y, uint32 width, uint32 height)
	{
		if (!scissorReg)
			return;
		uint32_t w[2];
		gx2reg_scissor(w, x, y, width, height);
		scissorReg->scissorTL = Raw<Latte::LATTE_PA_SC_GENERIC_SCISSOR_TL>(w[0]);
		scissorReg->scissorBR = Raw<Latte::LATTE_PA_SC_GENERIC_SCISSOR_BR>(w[1]);
	}

	void GX2SetScissorReg(GX2ScissorReg* scissorReg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_SCISSOR, (const uint8_t*)scissorReg));
	}

	void GX2GetScissorReg(GX2ScissorReg* scissorReg, uint32be* x, uint32be* y, uint32be* width, uint32be* height)
	{
		if (!scissorReg || !x || !y || !width || !height)
			return;
		uint32_t v[4];
		gx2reg_scissor_get(v, scissorReg->scissorTL.value().getRawValue(), scissorReg->scissorBR.value().getRawValue());
		*x = v[0];
		*y = v[1];
		*width = v[2];
		*height = v[3];
	}

	void GX2SetScissor(uint32 x, uint32 y, uint32 width, uint32 height)
	{
		GX2ScissorReg scissorReg;
		GX2InitScissorReg(&scissorReg, x, y, width, height);
		GX2SetScissorReg(&scissorReg);
	}

	void GX2SetDepthOnlyControl(bool depthTestEnable, bool depthWriteEnable, LATTE_DB_DEPTH_CONTROL::E_ZFUNC depthFunction)
	{
		// disables any currently set stencil test
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_ctx_words(words, Latte::REGADDR::DB_DEPTH_CONTROL, gx2reg_depth_only(depthTestEnable, depthWriteEnable, (uint32)depthFunction)));
	}

	void GX2SetDepthStencilControl(
		bool depthTestEnable, bool depthWriteEnable, LATTE_DB_DEPTH_CONTROL::E_ZFUNC depthFunction,
		bool stencilTestEnable, bool backStencilTestEnable, 
		LATTE_DB_DEPTH_CONTROL::E_STENCILFUNC frontStencilFunction, 
		LATTE_DB_DEPTH_CONTROL::E_STENCILACTION frontStencilZPass, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION frontStencilZFail, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION frontStencilFail,
		LATTE_DB_DEPTH_CONTROL::E_STENCILFUNC backStencilFunction, 
		LATTE_DB_DEPTH_CONTROL::E_STENCILACTION backStencilZPass, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION backStencilZFail, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION backStencilFail
	)
	{
		const uint32_t fields[GX2REG_DEPTH_FIELDS] = {depthTestEnable, depthWriteEnable, (uint32)depthFunction, stencilTestEnable, backStencilTestEnable,
			(uint32)frontStencilFunction, (uint32)frontStencilZPass, (uint32)frontStencilZFail, (uint32)frontStencilFail,
			(uint32)backStencilFunction, (uint32)backStencilZPass, (uint32)backStencilZFail, (uint32)backStencilFail};
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_ctx_words(words, Latte::REGADDR::DB_DEPTH_CONTROL, gx2reg_depth_control(fields)));
	}

	void GX2InitDepthStencilControlReg(
		GX2DepthStencilControlReg* depthStencilControlReg,
		bool depthTestEnable, bool depthWriteEnable, LATTE_DB_DEPTH_CONTROL::E_ZFUNC depthFunction,
		bool stencilTestEnable, bool backStencilTestEnable,
		LATTE_DB_DEPTH_CONTROL::E_STENCILFUNC frontStencilFunction,
		LATTE_DB_DEPTH_CONTROL::E_STENCILACTION frontStencilZPass, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION frontStencilZFail, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION frontStencilFail,
		LATTE_DB_DEPTH_CONTROL::E_STENCILFUNC backStencilFunction,
		LATTE_DB_DEPTH_CONTROL::E_STENCILACTION backStencilZPass, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION backStencilZFail, LATTE_DB_DEPTH_CONTROL::E_STENCILACTION backStencilFail)
	{
		const uint32_t fields[GX2REG_DEPTH_FIELDS] = {depthTestEnable, depthWriteEnable, (uint32)depthFunction, stencilTestEnable, backStencilTestEnable,
			(uint32)frontStencilFunction, (uint32)frontStencilZPass, (uint32)frontStencilZFail, (uint32)frontStencilFail,
			(uint32)backStencilFunction, (uint32)backStencilZPass, (uint32)backStencilZFail, (uint32)backStencilFail};
		const auto reg = Raw<Latte::LATTE_DB_DEPTH_CONTROL>(gx2reg_depth_control(fields));
		if (depthStencilControlReg)
			depthStencilControlReg->reg = reg;
	}

	void GX2SetDepthStencilControlReg(GX2DepthStencilControlReg* depthStencilControlReg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_DEPTH_STENCIL, (const uint8_t*)depthStencilControlReg));
	}

	void GX2GetDepthStencilControlReg(
		GX2DepthStencilControlReg* depthStencilControlReg,
		uint32be* depthTestEnable, uint32be* depthWriteEnable, uint32be* depthFunction,
		uint32be* stencilTestEnable, uint32be* backStencilTestEnable,
		uint32be* frontStencilFunction,
		uint32be* frontStencilZPass, uint32be* frontStencilZFail, uint32be* frontStencilFail,
		uint32be* backStencilFunction,
		uint32be* backStencilZPass, uint32be* backStencilZFail, uint32be* backStencilFail)
	{
		// used by Hyrule Warriors
		uint32be* out[GX2REG_DEPTH_FIELDS] = {depthTestEnable, depthWriteEnable, depthFunction, stencilTestEnable, backStencilTestEnable,
			frontStencilFunction, frontStencilZPass, frontStencilZFail, frontStencilFail, backStencilFunction, backStencilZPass, backStencilZFail, backStencilFail};
		if (!depthStencilControlReg)
			return;
		uint32_t f[GX2REG_DEPTH_FIELDS];
		gx2reg_depth_control_get(f, depthStencilControlReg->reg.value().getRawValue());
		for (uint32 i = 0; i < GX2REG_DEPTH_FIELDS; i++)
		{
			if (out[i])
				*out[i] = f[i];
		}
	}

	void GX2InitStencilMaskReg(GX2StencilMaskReg* stencilMaskReg, uint8 compareMaskFront, uint8 writeMaskFront, uint8 refFront, uint8 compareMaskBack, uint8 writeMaskBack, uint8 refBack)
	{
		if (!stencilMaskReg)
			return;
		uint32_t w[2];
		gx2reg_stencil_mask(w, compareMaskFront, writeMaskFront, refFront, compareMaskBack, writeMaskBack, refBack);
		stencilMaskReg->stencilRefMaskFrontReg = Raw<LATTE_DB_STENCILREFMASK>(w[0]);
		stencilMaskReg->stencilRefMaskBackReg = Raw<LATTE_DB_STENCILREFMASK_BF>(w[1]);
	}

	void GX2SetStencilMask(uint8 compareMaskFront, uint8 writeMaskFront, uint8 refFront, uint8 compareMaskBack, uint8 writeMaskBack, uint8 refBack)
	{
		uint32_t w[2];
		gx2reg_stencil_mask(w, compareMaskFront, writeMaskFront, refFront, compareMaskBack, writeMaskBack, refBack);
		uint32 words[GX2W_MAX];
		uint32 n = gx2w_ctx_words(words, REGADDR::DB_STENCILREFMASK, w[0]);
		n += gx2w_ctx_words(words + n, REGADDR::DB_STENCILREFMASK_BF, w[1]);
		_GX2SubmitStateWords(words, n);
	}

	void GX2SetStencilMaskReg(GX2StencilMaskReg* stencilMaskReg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_STENCIL_MASK, (const uint8_t*)stencilMaskReg));
	}

	void GX2SetPrimitiveRestartIndex(uint32 restartIndex)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_ctx_words(words, Latte::REGADDR::VGT_MULTI_PRIM_IB_RESET_INDX, restartIndex));
	}

	void GX2InitTargetChannelMasksReg(GX2TargetChannelMaskReg* reg, GX2_CHANNELMASK t0, GX2_CHANNELMASK t1, GX2_CHANNELMASK t2, GX2_CHANNELMASK t3, GX2_CHANNELMASK t4, GX2_CHANNELMASK t5, GX2_CHANNELMASK t6, GX2_CHANNELMASK t7)
	{
		if (!reg)
			return;
		const uint32_t t[8] = {(uint32)t0, (uint32)t1, (uint32)t2, (uint32)t3, (uint32)t4, (uint32)t5, (uint32)t6, (uint32)t7};
		reg->reg = Raw<Latte::LATTE_CB_TARGET_MASK>(gx2reg_channel_masks(t));
	}

	void GX2SetTargetChannelMasksReg(GX2TargetChannelMaskReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_CHANNEL_MASKS, (const uint8_t*)reg));
	}

	void GX2SetTargetChannelMasks(GX2_CHANNELMASK t0, GX2_CHANNELMASK t1, GX2_CHANNELMASK t2, GX2_CHANNELMASK t3, GX2_CHANNELMASK t4, GX2_CHANNELMASK t5, GX2_CHANNELMASK t6, GX2_CHANNELMASK t7)
	{
		GX2TargetChannelMaskReg tmpReg;
		GX2InitTargetChannelMasksReg(&tmpReg, t0, t1, t2, t3, t4, t5, t6, t7);
		GX2SetTargetChannelMasksReg(&tmpReg);
	}

	static_assert(sizeof(GX2_CHANNELMASK) == 4);

	void GX2GetTargetChannelMasksReg(GX2TargetChannelMaskReg* reg, betype<GX2_CHANNELMASK>* t0, betype<GX2_CHANNELMASK>* t1, betype<GX2_CHANNELMASK>* t2, betype<GX2_CHANNELMASK>* t3,
									betype<GX2_CHANNELMASK>* t4, betype<GX2_CHANNELMASK>* t5, betype<GX2_CHANNELMASK>* t6, betype<GX2_CHANNELMASK>* t7)
	{
		betype<GX2_CHANNELMASK>* out[8] = {t0, t1, t2, t3, t4, t5, t6, t7};
		if (!reg)
			return;
		uint32_t t[8];
		gx2reg_channel_masks_get(t, reg->reg.value().get_MASK());
		for (uint32 i = 0; i < 8; i++)
		{
			if (out[i])
				*out[i] = (GX2_CHANNELMASK)t[i];
		}
	}

	void GX2InitBlendControlReg(GX2BlendControlReg* reg, uint32 renderTargetIndex, GX2_BLENDFACTOR colorSrcFactor, GX2_BLENDFACTOR colorDstFactor, GX2_BLENDFUNC colorCombineFunc, uint32 separateAlphaBlend, GX2_BLENDFACTOR alphaSrcFactor, GX2_BLENDFACTOR alphaDstFactor, GX2_BLENDFUNC alphaCombineFunc)
	{
		if (!reg)
			return;
		reg->index = renderTargetIndex;
		reg->reg = Raw<Latte::LATTE_CB_BLENDN_CONTROL>(gx2reg_blend_control((uint32)colorSrcFactor, (uint32)colorDstFactor, (uint32)colorCombineFunc,
			separateAlphaBlend, (uint32)alphaSrcFactor, (uint32)alphaDstFactor, (uint32)alphaCombineFunc));
	}

	void GX2SetBlendControlReg(GX2BlendControlReg* reg)
	{
		// a target past the eight would set other context registers
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_blend_words(words, (const uint8_t*)reg));
	}

	void GX2SetBlendControl(uint32 renderTargetIndex, GX2_BLENDFACTOR colorSrcFactor, GX2_BLENDFACTOR colorDstFactor, GX2_BLENDFUNC colorCombineFunc, uint32 separateAlphaBlend, GX2_BLENDFACTOR alphaSrcFactor, GX2_BLENDFACTOR alphaDstFactor, GX2_BLENDFUNC alphaCombineFunc)
	{
		GX2BlendControlReg tmpReg;
		GX2InitBlendControlReg(&tmpReg, renderTargetIndex, colorSrcFactor, colorDstFactor, colorCombineFunc, separateAlphaBlend, alphaSrcFactor, alphaDstFactor, alphaCombineFunc);
		GX2SetBlendControlReg(&tmpReg);
	}

	void GX2InitBlendConstantColorReg(GX2BlendConstantColorReg* reg, float red, float green, float blue, float alpha)
	{
		if (!reg)
			return;
		uint32_t w[4];
		gx2reg_blend_constant(w, red, green, blue, alpha);
		reg->regRed = Raw<Latte::LATTE_CB_BLEND_RED>(w[0]);
		reg->regGreen = Raw<Latte::LATTE_CB_BLEND_GREEN>(w[1]);
		reg->regBlue = Raw<Latte::LATTE_CB_BLEND_BLUE>(w[2]);
		reg->regAlpha = Raw<Latte::LATTE_CB_BLEND_ALPHA>(w[3]);
	}

	void GX2SetBlendConstantColorReg(GX2BlendConstantColorReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_BLEND_CONSTANT, (const uint8_t*)reg));
	}

	void GX2SetBlendConstantColor(float red, float green, float blue, float alpha)
	{
		GX2BlendConstantColorReg tmpReg;
		GX2InitBlendConstantColorReg(&tmpReg, red, green, blue, alpha);
		GX2SetBlendConstantColorReg(&tmpReg);
	}

	void GX2InitHiStencilInfoRegs(GX2HiStencilInfoReg* hiStencilInfo)
	{
		// seen in Color Splash
		// but the game never calls GX2SetHiStencilInfo thus this has no effect
	}

	void GX2InitPointSizeReg(GX2PointSizeReg* reg, float width, float height)
	{
		if (reg)
			reg->reg = Raw<Latte::LATTE_PA_SU_POINT_SIZE>(gx2reg_point_size(width, height));
	}

	void GX2SetPointSizeReg(GX2PointSizeReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_POINT_SIZE, (const uint8_t*)reg));
	}

	void GX2SetPointSize(float width, float height)
	{
		GX2PointSizeReg tmpReg;
		GX2InitPointSizeReg(&tmpReg, width, height);
		GX2SetPointSizeReg(&tmpReg);
	}

	void GX2InitPointLimitsReg(GX2PointLimitsReg* reg, float minSize, float maxSize)
	{
		if (reg)
			reg->reg = Raw<Latte::LATTE_PA_SU_POINT_MINMAX>(gx2reg_point_limits(minSize, maxSize));
	}

	void GX2SetPointLimitsReg(GX2PointLimitsReg* reg)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_reg_words(words, GX2W_POINT_LIMITS, (const uint8_t*)reg));
	}

	void GX2SetPointLimits(float minSize, float maxSize)
	{
		GX2PointLimitsReg tmpReg;
		GX2InitPointLimitsReg(&tmpReg, minSize, maxSize);
		GX2SetPointLimitsReg(&tmpReg);
	}

	enum class GX2_SPECIAL_STATE : uint32
	{
		FAST_CLEAR = 0,
		FAST_CLEAR_HIZ = 1,
	};

	void GX2SetSpecialState(GX2_SPECIAL_STATE stateId, uint32 isEnabled)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitStateWords(words, gx2w_special_words(words, (uint32)stateId, isEnabled));
	}

	void GX2StateInit()
	{
		cafeExportRegister("gx2", GX2InitAlphaTestReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetAlphaTestReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetAlphaTest, LogType::GX2);

		cafeExportRegister("gx2", GX2InitColorControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetColorControl, LogType::GX2);
		cafeExportRegister("gx2", GX2SetColorControlReg, LogType::GX2);

		cafeExportRegister("gx2", GX2InitPolygonControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPolygonControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPolygonControl, LogType::GX2);
		cafeExportRegister("gx2", GX2SetCullOnlyControl, LogType::GX2);

		cafeExportRegister("gx2", GX2InitPolygonOffsetReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPolygonOffsetReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPolygonOffset, LogType::GX2);

		cafeExportRegister("gx2", GX2SetRasterizerClipControl, LogType::GX2);
		cafeExportRegister("gx2", GX2SetRasterizerClipControlHalfZ, LogType::GX2);
		cafeExportRegister("gx2", GX2SetRasterizerClipControlEx, LogType::GX2);

		cafeExportRegister("gx2", GX2InitViewportReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetViewportReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetViewport, LogType::GX2);

		cafeExportRegister("gx2", GX2InitScissorReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetScissorReg, LogType::GX2);
		cafeExportRegister("gx2", GX2GetScissorReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetScissor, LogType::GX2);

		cafeExportRegister("gx2", GX2InitDepthStencilControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetDepthStencilControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2GetDepthStencilControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetDepthOnlyControl, LogType::GX2);
		cafeExportRegister("gx2", GX2SetDepthStencilControl, LogType::GX2);

		cafeExportRegister("gx2", GX2InitStencilMaskReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetStencilMask, LogType::GX2);
		cafeExportRegister("gx2", GX2SetStencilMaskReg, LogType::GX2);

		cafeExportRegister("gx2", GX2SetPrimitiveRestartIndex, LogType::GX2);

		cafeExportRegister("gx2", GX2InitTargetChannelMasksReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetTargetChannelMasksReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetTargetChannelMasks, LogType::GX2);
		cafeExportRegister("gx2", GX2GetTargetChannelMasksReg, LogType::GX2);

		cafeExportRegister("gx2", GX2InitBlendControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetBlendControlReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetBlendControl, LogType::GX2);

		cafeExportRegister("gx2", GX2InitBlendConstantColorReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetBlendConstantColorReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetBlendConstantColor, LogType::GX2);
		cafeExportRegister("gx2", GX2InitHiStencilInfoRegs, LogType::GX2);

		cafeExportRegister("gx2", GX2InitPointSizeReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPointSizeReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPointSize, LogType::GX2);
		cafeExportRegister("gx2", GX2InitPointLimitsReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPointLimitsReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPointLimits, LogType::GX2);

		cafeExportRegister("gx2", GX2SetSpecialState, LogType::GX2);
	}

}
