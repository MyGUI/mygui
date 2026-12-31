/*
 * This source file is part of MyGUI. For the latest info, see http://mygui.info/
 * Distributed under the MIT License
 * (See accompanying file COPYING.MIT or copy at http://opensource.org/licenses/MIT)
 */

#include "MyGUI_Precompiled.h"
#include "MyGUI_EditText.h"
#include "MyGUI_CoordConverter.h"
#include "MyGUI_RenderItem.h"
#include "MyGUI_FontManager.h"
#include "MyGUI_RenderManager.h"
#include "MyGUI_LanguageManager.h"
#include "MyGUI_TextIterator.h"
#include "MyGUI_IRenderTarget.h"
#include "MyGUI_FontData.h"
#include "MyGUI_CommonStateInfo.h"
#include "MyGUI_GeometryUtility.h"

namespace MyGUI
{

	const size_t SIMPLETEXT_COUNT_VERTEX = 32 * VertexQuad::VertexCount;

	EditText::EditText() :
		mCountVertex(SIMPLETEXT_COUNT_VERTEX)
	{
		mVertexFormat = RenderManager::getInstance().getVertexFormat();
	}

	void EditText::setVisible(bool _visible)
	{
		if (mVisible == _visible)
			return;
		mVisible = _visible;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::_correctView()
	{
		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::_setAlign(const IntSize& _oldsize)
	{
		if (mWordWrap)
		{
			// old coord is passed
			int width = mCroppedParent->getWidth();
			if (mOldWidth != width)
			{
				mOldWidth = width;
				mTextOutDate = true;
			}
		}

		auto [coord, resize, move] = CoordConverter::applyAlign(mAlign, mCoord, mCroppedParent->getSize(), _oldsize);
		mCoord = coord;
		if (resize)
			mIsMargin = true;

		mCurrentCoord = mCoord;
		_updateView();
	}

	void EditText::_updateView()
	{
		bool margin = _checkMargin();

		mEmptyView = ((0 >= _getViewWidth()) || (0 >= _getViewHeight()));

		mCurrentCoord.left = mCoord.left + mMargin.left;
		mCurrentCoord.top = mCoord.top + mMargin.top;

		// viewport became invalid
		if (margin)
		{
			if (_checkOutsideUnrotated())
			{
				// remember current state
				mIsMargin = margin;

				// update before exit
				if (nullptr != mNode)
					mNode->outOfDate(mRenderItem);
				return;
			}
		}

		// we are clipped or were clipped
		if (mIsMargin || margin)
		{
			mCurrentCoord.width = _getViewWidth();
			mCurrentCoord.height = _getViewHeight();
		}

		// remember current state
		mIsMargin = margin;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::setCaption(const UString& _value)
	{
		// Compare only when unchanged text can preserve the current layout.
		if (!mTextOutDate && mCaption == _value)
			return;

		mCaption = _value;
		mTextOutDate = true;

		checkVertexSize();

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::checkVertexSize()
	{
		// reallocate if we need more vertices (extra vertices for selection * 2 and cursor)
		size_t need = (mCaption.size() * (mShadow ? 3 : 2) + 2) * VertexQuad::VertexCount;
		if (mCountVertex < need)
		{
			mCountVertex = need + SIMPLETEXT_COUNT_VERTEX;
			if (nullptr != mRenderItem)
				mRenderItem->reallockDrawItem(this, mCountVertex);
		}
	}

	unsigned int EditText::getMixedNativeAlpha(float secondAlpha) const
	{
		return (uint8)(mAlpha * secondAlpha * 255) << 24;
	}

	const UString& EditText::getCaption() const
	{
		return mCaption;
	}

	void EditText::setTextColour(const Colour& _value)
	{
		mManualColour = true;
		_setTextColour(_value);
	}

	void EditText::_setTextColour(const Colour& _value)
	{
		if (mColour == _value)
			return;

		mColour = _value;
		mCurrentColourNative = texture_utility::toNativeColour(mColour, mVertexFormat);

		mCurrentColourNative = (mCurrentColourNative & 0x00FFFFFF) | getMixedNativeAlpha(mColour.alpha);
		mInverseColourNative = mCurrentColourNative ^ 0x00FFFFFF;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	const Colour& EditText::getTextColour() const
	{
		return mColour;
	}

	void EditText::setAlpha(float _value)
	{
		if (mAlpha == _value)
			return;
		mAlpha = _value;

		mCurrentColourNative = (mCurrentColourNative & 0x00FFFFFF) | getMixedNativeAlpha(mColour.alpha);
		mShadowColourNative = (mShadowColourNative & 0x00FFFFFF) | getMixedNativeAlpha(mShadowColour.alpha);
		mCursorColourNative = (mCursorColourNative & 0x00FFFFFF) | getMixedNativeAlpha(mCursorColour.alpha);
		mInverseColourNative = mCurrentColourNative ^ 0x00FFFFFF;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::setFontName(std::string_view _value)
	{
		mTexture = nullptr;
		mFont = FontManager::getInstance().getByName(_value);
		if (mFont != nullptr)
		{
			mTexture = mFont->getTextureFont();

			// set default font height
			if (mFont->getDefaultHeight() != 0 && !mCustomFontHeight)
			{
				mFontHeight = mFont->getDefaultHeight();
			}
		}

		mTextOutDate = true;

		// if we were attached, remove ourselves
		if (nullptr != mRenderItem)
		{
			mRenderItem->removeDrawItem(this);
			mRenderItem = nullptr;
		}

		// if there is a texture, attach
		if (nullptr != mTexture && nullptr != mNode)
		{
			mRenderItem = mNode->addToRenderItem(mTexture, false);
			mRenderItem->addDrawItem(this, mCountVertex);
		}

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	std::string_view EditText::getFontName() const
	{
		return mFont->getResourceName();
	}

	void EditText::setFontHeight(int _value)
	{
		mCustomFontHeight = _value;
		if (!mCustomFontHeight && mFont)
			mFontHeight = mFont->getDefaultHeight();
		else
			mFontHeight = _value;

		_invalidateTextLayout();
	}

	int EditText::getFontHeight() const
	{
		return mFontHeight;
	}

	void EditText::createDrawItem(ITexture* _texture, ILayerNode* _node)
	{
		mNode = _node;
		// if there is already a texture, attach (relevant for layer change)
		if (nullptr != mTexture)
		{
			MYGUI_ASSERT(!mRenderItem, "mRenderItem must be nullptr");

			mRenderItem = mNode->addToRenderItem(mTexture, false);
			mRenderItem->addDrawItem(this, mCountVertex);
		}
	}

	void EditText::destroyDrawItem()
	{
		if (nullptr != mRenderItem)
		{
			mRenderItem->removeDrawItem(this);
			mRenderItem = nullptr;
		}
		mNode = nullptr;
	}

	size_t EditText::getTextSelectionStart() const
	{
		return mStartSelect;
	}

	size_t EditText::getTextSelectionEnd() const
	{
		return mEndSelect;
	}

	void EditText::setTextSelection(size_t _start, size_t _end)
	{
		if (mStartSelect == _start && mEndSelect == _end)
			return;
		mStartSelect = _start;
		mEndSelect = _end;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	bool EditText::getSelectBackground() const
	{
		return mBackgroundNormal;
	}

	void EditText::setSelectBackground(bool _normal)
	{
		if (mBackgroundNormal == _normal)
			return;
		mBackgroundNormal = _normal;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	bool EditText::isVisibleCursor() const
	{
		return mVisibleCursor;
	}

	void EditText::setVisibleCursor(bool _value)
	{
		if (mVisibleCursor == _value)
			return;
		mVisibleCursor = _value;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::setCursorColour(const Colour& _value)
	{
		if (mManualCursorColour && mCursorColour == _value)
			return;

		mManualCursorColour = true;
		mCursorColour = _value;
		mCursorColourNative = texture_utility::toNativeColour(mCursorColour, mVertexFormat);
		mCursorColourNative = (mCursorColourNative & 0x00FFFFFF) | getMixedNativeAlpha(mCursorColour.alpha);

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	const Colour& EditText::getCursorColour() const
	{
		return mCursorColour;
	}

	size_t EditText::getCursorPosition() const
	{
		return mCursorPosition;
	}

	void EditText::setCursorPosition(size_t _index)
	{
		if (mCursorPosition == _index)
			return;
		mCursorPosition = _index;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::setTextAlign(Align _value)
	{
		if (mTextAlign == _value)
			return;
		mTextAlign = _value;

		_invalidateTextLayout();
	}

	Align EditText::getTextAlign() const
	{
		return mTextAlign;
	}

	IntSize EditText::getTextSize() const
	{
		// if need to update, or screen proportions changed
		if (mTextOutDate)
			updateRawData();

		IntSize size = mTextView.getViewSize();
		// plus cursor size
		if (mIsAddCursorWidth)
			size.width += 2;

		if (mShadow)
		{
			if (!mIsAddCursorWidth)
				size.width++;
			size.height++;
		}

		return size;
	}

	const VectorLineInfo& EditText::getLineInfo() const
	{
		return mTextView.getData();
	}

	void EditText::setViewOffset(const IntPoint& _point)
	{
		if (mViewOffset == _point)
			return;
		mViewOffset = _point;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	IntPoint EditText::getViewOffset() const
	{
		return mViewOffset;
	}

	size_t EditText::getCursorPosition(const IntPoint& _point) const
	{
		if (nullptr == mFont)
			return 0;

		if (mTextOutDate)
			updateRawData();

		IntPoint point = _point;
		point -= mCroppedParent->getAbsolutePosition();
		point += mViewOffset;
		point -= mCoord.point();

		return mTextView.getCursorPosition(point);
	}

	IntCoord EditText::getCursorCoord(size_t _position) const
	{
		if (nullptr == mFont)
			return {};

		if (mTextOutDate)
			updateRawData();

		IntPoint point = mTextView.getCursorPoint(_position);
		point += mCroppedParent->getAbsolutePosition();
		point -= mViewOffset;
		point += mCoord.point();

		return {point.left, point.top, 2, mFontHeight};
	}

	void EditText::setShiftText(bool _value)
	{
		if (mShiftText == _value)
			return;
		mShiftText = _value;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::setWordWrap(bool _value)
	{
		if (mWordWrap == _value)
			return;
		mWordWrap = _value;
		_invalidateTextLayout();
	}

	void EditText::_invalidateTextLayout()
	{
		mTextOutDate = true;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::updateRawData() const
	{
		if (nullptr == mFont)
			return;
		// reset flags
		mTextOutDate = false;

		int width = -1;
		if (mWordWrap)
		{
			width = mCoord.width;
			// word wrap by the width we actually use
			if (mIsAddCursorWidth)
				width -= 2;
		}

		mTextView.update(mCaption, mFont, mFontHeight, mTextAlign, mVertexFormat, width);
	}

	void EditText::setStateData(IStateInfo* _data)
	{
		EditTextStateInfo* data = _data->castType<EditTextStateInfo>();
		if (!mManualColour && data->getColour() != Colour::Zero)
			_setTextColour(data->getColour());
		setShiftText(data->getShift());
	}

	void EditText::doRender()
	{
		if (nullptr == mFont || !mVisible || mEmptyView)
			return;

		if (mRenderItem->getCurrentUpdate() || mTextOutDate)
			updateRawData();

		Vertex* vertex = mRenderItem->getCurrentVertexBuffer();

		const RenderTargetInfo& renderTargetInfo = mRenderItem->getRenderTarget()->getInfo();

		// number of rendered vertices
		size_t vertexCount = 0;

		// current colours
		uint32 colour = mCurrentColourNative;
		uint32 inverseColour = mInverseColourNative;
		uint32 selectedColour = mInvertSelect ? inverseColour : colour | 0x00FFFFFF;

		const VectorLineInfo& textViewData = mTextView.getData();

		float top = (float)(-mViewOffset.top + mCoord.top);

		FloatRect vertexRect;

		const FloatRect& selectedUVRect =
			mFont->getGlyphInfo(mBackgroundNormal ? FontCodeType::Selected : FontCodeType::SelectedBack)->uvRect;

		for (const auto& line : textViewData)
		{
			size_t index = line.startPosition;
			float left = (float)(line.offset - mViewOffset.left + mCoord.left);

			// Pass 1: find selection bounds on this line.
			float selLeft = 0, selRight = 0;
			bool hasSelection = false;
			if (mStartSelect < mEndSelect)
			{
				float pos = left;
				size_t charIndex = index;
				for (const auto& sym : line.symbols)
				{
					if (sym.isColour())
						continue;

					pos += sym.getKerning();

					if (charIndex >= mStartSelect && charIndex < mEndSelect)
					{
						if (!hasSelection)
							selLeft = pos;
						selRight = pos + sym.getAdvance();
						hasSelection = true;
					}
					pos += sym.getAdvance();
					charIndex++;
				}
			}

			// Draw one selection rectangle for the entire line.
			if (hasSelection)
			{
				vertexRect.set(selLeft, top, selRight, top + (float)mFontHeight);
				drawGlyph(renderTargetInfo, vertex, vertexCount, vertexRect, selectedUVRect, selectedColour);
			}

			// Pass 2: render glyphs.
			for (const auto& sym : line.symbols)
			{
				if (sym.isColour())
				{
					colour = sym.getColour() | (colour & 0xFF000000);
					inverseColour = colour ^ 0x00FFFFFF;
					continue;
				}

				bool select = index >= mStartSelect && index < mEndSelect;

				left += sym.getKerning();

				// Render the glyph shadow, if any.
				if (mShadow)
				{
					vertexRect.left = left + sym.getBearingX() + 1.0f;
					vertexRect.top = top + sym.getBearingY() + 1.0f;
					vertexRect.right = vertexRect.left + sym.getWidth();
					vertexRect.bottom = vertexRect.top + sym.getHeight();

					drawGlyph(renderTargetInfo, vertex, vertexCount, vertexRect, sym.getUVRect(), mShadowColourNative);
				}

				// Render the glyph itself.
				vertexRect.left = left + sym.getBearingX();
				vertexRect.top = top + sym.getBearingY();
				vertexRect.right = vertexRect.left + sym.getWidth();
				vertexRect.bottom = vertexRect.top + sym.getHeight();

				drawGlyph(
					renderTargetInfo,
					vertex,
					vertexCount,
					vertexRect,
					sym.getUVRect(),
					(!select || !mInvertSelect) ? colour : inverseColour);

				left += sym.getAdvance();
				++index;
			}

			top += mFontHeight;
		}

		// Render the cursor, if any, last.
		if (mVisibleCursor)
		{
			IntPoint point = mTextView.getCursorPoint(mCursorPosition) - mViewOffset + mCoord.point();
			const GlyphInfo* cursorGlyph = mFont->getGlyphInfo(static_cast<Char>(FontCodeType::Cursor));
			vertexRect.set(
				(float)point.left,
				(float)point.top,
				(float)point.left + cursorGlyph->width,
				(float)(point.top + mFontHeight));

			drawGlyph(
				renderTargetInfo,
				vertex,
				vertexCount,
				vertexRect,
				cursorGlyph->uvRect,
				mManualCursorColour ? mCursorColourNative : (mCurrentColourNative | 0x00FFFFFF));
		}

		// number of actually rendered vertices
		mRenderItem->setLastVertexCount(vertexCount);
	}

	void EditText::setInvertSelected(bool _value)
	{
		if (mInvertSelect == _value)
			return;
		mInvertSelect = _value;

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	bool EditText::getInvertSelected() const
	{
		return mInvertSelect;
	}

	bool EditText::getShadow() const
	{
		return mShadow;
	}

	void EditText::setShadow(bool _value)
	{
		if (mShadow == _value)
			return;
		mShadow = _value;
		mTextOutDate = true;

		checkVertexSize();

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	void EditText::setShadowColour(const Colour& _value)
	{
		if (mShadowColour == _value)
			return;
		mShadowColour = _value;
		mShadowColourNative = texture_utility::toNativeColour(mShadowColour, mVertexFormat);

		mShadowColourNative = (mShadowColourNative & 0x00FFFFFF) | getMixedNativeAlpha(mShadowColour.alpha);

		if (nullptr != mNode)
			mNode->outOfDate(mRenderItem);
	}

	const Colour& EditText::getShadowColour() const
	{
		return mShadowColour;
	}

	void EditText::drawQuad(
		Vertex*& _vertex,
		size_t& _vertexCount,
		const FloatRect& _vertexRect,
		float _vertexZ,
		const FloatRect& _textureRect,
		uint32 _colour) const
	{
		_vertex[0].x = _vertexRect.left;
		_vertex[0].y = _vertexRect.top;
		_vertex[0].z = _vertexZ;
		_vertex[0].colour = _colour;
		_vertex[0].u = _textureRect.left;
		_vertex[0].v = _textureRect.top;

		_vertex[2].x = _vertexRect.left;
		_vertex[2].y = _vertexRect.bottom;
		_vertex[2].z = _vertexZ;
		_vertex[2].colour = _colour;
		_vertex[2].u = _textureRect.left;
		_vertex[2].v = _textureRect.bottom;

		_vertex[1].x = _vertexRect.right;
		_vertex[1].y = _vertexRect.top;
		_vertex[1].z = _vertexZ;
		_vertex[1].colour = _colour;
		_vertex[1].u = _textureRect.right;
		_vertex[1].v = _textureRect.top;

		_vertex[3].x = _vertexRect.right;
		_vertex[3].y = _vertexRect.top;
		_vertex[3].z = _vertexZ;
		_vertex[3].colour = _colour;
		_vertex[3].u = _textureRect.right;
		_vertex[3].v = _textureRect.top;

		_vertex[5].x = _vertexRect.left;
		_vertex[5].y = _vertexRect.bottom;
		_vertex[5].z = _vertexZ;
		_vertex[5].colour = _colour;
		_vertex[5].u = _textureRect.left;
		_vertex[5].v = _textureRect.bottom;

		_vertex[4].x = _vertexRect.right;
		_vertex[4].y = _vertexRect.bottom;
		_vertex[4].z = _vertexZ;
		_vertex[4].colour = _colour;
		_vertex[4].u = _textureRect.right;
		_vertex[4].v = _textureRect.bottom;

		_vertex += VertexQuad::VertexCount;
		_vertexCount += VertexQuad::VertexCount;
	}

	void EditText::drawGlyph(
		const RenderTargetInfo& _renderTargetInfo,
		Vertex*& _vertex,
		size_t& _vertexCount,
		FloatRect _vertexRect,
		FloatRect _textureRect,
		uint32 _colour) const
	{
		// character extends left
		float leftClip = (float)mCurrentCoord.left - _vertexRect.left;
		if (leftClip > 0.0f)
		{
			if ((float)mCurrentCoord.left < _vertexRect.right)
			{
				_textureRect.left += _textureRect.width() * leftClip / _vertexRect.width();
				_vertexRect.left += leftClip;
			}
			else
			{
				return;
			}
		}

		// character extends right
		float rightClip = _vertexRect.right - (float)mCurrentCoord.right();
		if (rightClip > 0.0f)
		{
			if (_vertexRect.left < (float)mCurrentCoord.right())
			{
				_textureRect.right -= _textureRect.width() * rightClip / _vertexRect.width();
				_vertexRect.right -= rightClip;
			}
			else
			{
				return;
			}
		}

		// character extends up
		float topClip = (float)mCurrentCoord.top - _vertexRect.top;
		if (topClip > 0.0f)
		{
			if ((float)mCurrentCoord.top < _vertexRect.bottom)
			{
				_textureRect.top += _textureRect.height() * topClip / _vertexRect.height();
				_vertexRect.top += topClip;
			}
			else
			{
				return;
			}
		}

		// character extends down
		float bottomClip = _vertexRect.bottom - (float)mCurrentCoord.bottom();
		if (bottomClip > 0.0f)
		{
			if (_vertexRect.top < (float)mCurrentCoord.bottom())
			{
				_textureRect.bottom -= _textureRect.height() * bottomClip / _vertexRect.height();
				_vertexRect.bottom -= bottomClip;
			}
			else
			{
				return;
			}
		}

		const float shift = mShiftText ? 1.0f : 0.0f;
		const FloatRect vertexRect = geometry_utility::toRenderTarget(
			FloatRect(_vertexRect.left, _vertexRect.top + shift, _vertexRect.right, _vertexRect.bottom + shift),
			_renderTargetInfo,
			mCroppedParent->getAbsolutePosition());

		drawQuad(_vertex, _vertexCount, vertexRect, mNode->getNodeDepth(), _textureRect, _colour);
	}

} // namespace MyGUI
