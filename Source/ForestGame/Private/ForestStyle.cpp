#include "ForestStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace ForestStyle
{
	const FLinearColor Cream(0.97f, 0.94f, 0.85f, 1.0f);
	const FLinearColor Dim(0.6f, 0.58f, 0.52f, 1.0f);
	const FLinearColor Gold(0.98f, 0.78f, 0.4f, 1.0f);
	const FLinearColor Moss(0.62f, 0.82f, 0.5f, 1.0f);
	const FLinearColor CardIdle(0.11f, 0.1f, 0.07f, 0.82f);
	const FLinearColor CardChosen(0.62f, 0.44f, 0.14f, 0.95f);

	namespace
	{
		/** A row of keycaps and words, rebuilt when the words change (the language, the workbench near or not). */
		class SHints : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SHints) {}
			SLATE_END_ARGS()

			void Construct(const FArguments&, TFunction<TArray<FString>()> InPairs)
			{
				Pairs = MoveTemp(InPairs);
				Refresh();
			}

			virtual void Tick(const FGeometry& Geometry, const double Time, const float Delta) override
			{
				Refresh();
			}

		private:
			void Refresh()
			{
				TArray<FString> Now = Pairs ? Pairs() : TArray<FString>();
				if (Now == Shown && Box.IsValid())
				{
					return;
				}
				Shown = Now;
				Box = SNew(SHorizontalBox);
				for (int32 Index = 0; Index + 1 < Now.Num(); Index += 2)
				{
					TArray<FString> Keys;
					Now[Index].ParseIntoArray(Keys, TEXT("|"));
					for (const FString& Each : Keys)
					{
						Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))[Key(Each)];
					}
					Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(2.0f, 0.0f, 16.0f, 0.0f))
					[
						SNew(STextBlock).Font(SmallFont(11)).ColorAndOpacity(Dim).Text(FText::FromString(Now[Index + 1]))
					];
				}
				ChildSlot[Box.ToSharedRef()];
			}

			TFunction<TArray<FString>()> Pairs;
			TArray<FString> Shown;
			TSharedPtr<SHorizontalBox> Box;
		};

		// Warm, dark wood, a little see-through; the edge a soft old gold.
		const FLinearColor Wood(0.035f, 0.03f, 0.02f, 0.86f);
		const FLinearColor Edge(0.85f, 0.62f, 0.3f, 0.55f);
	}

	const FSlateBrush* Panel()
	{
		static const FSlateRoundedBoxBrush Brush(Wood, 14.0f, Edge, 1.5f);
		return &Brush;
	}

	const FSlateBrush* Badge()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor(0.035f, 0.03f, 0.02f, 0.7f), 12.0f, FLinearColor(0.85f, 0.62f, 0.3f, 0.35f), 1.0f);
		return &Brush;
	}

	const FSlateBrush* Card()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 8.0f);
		return &Brush;
	}

	const FSlateBrush* CardSelected()
	{
		static const FSlateRoundedBoxBrush Brush(CardChosen, 8.0f, FLinearColor(1.0f, 0.86f, 0.5f, 0.95f), 2.0f);
		return &Brush;
	}

	const FButtonStyle& Button()
	{
		static const FButtonStyle Style = []()
		{
			FButtonStyle Each = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			Each.SetNormal(FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.8f), 10.0f, FLinearColor(1.0f, 0.85f, 0.55f, 0.35f), 1.0f));
			Each.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1.0f, 0.95f, 0.85f, 1.0f), 10.0f, FLinearColor(1.0f, 0.82f, 0.45f, 1.0f), 2.0f));
			Each.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.7f, 0.62f, 0.5f, 1.0f), 10.0f, FLinearColor(1.0f, 0.82f, 0.45f, 1.0f), 2.0f));
			Each.SetNormalPadding(FMargin(0.0f));
			Each.SetPressedPadding(FMargin(0.0f, 1.0f, 0.0f, 0.0f));
			return Each;
		}();
		return Style;
	}

	const FSlateBrush* Rule()
	{
		static const FSlateColorBrush Brush(FLinearColor(0.85f, 0.62f, 0.3f, 0.45f));
		return &Brush;
	}

	FSlateFontInfo TitleFont(int32 Size)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		Font.LetterSpacing = 60;
		return Font;
	}

	FSlateFontInfo BodyFont(int32 Size)
	{
		return FCoreStyle::GetDefaultFontStyle("Regular", Size);
	}

	FSlateFontInfo SmallFont(int32 Size)
	{
		return FCoreStyle::GetDefaultFontStyle("Regular", Size);
	}

	TSharedRef<SWidget> Key(const FString& Name)
	{
		static const FSlateRoundedBoxBrush Cap(FLinearColor(0.93f, 0.88f, 0.76f, 0.95f), 5.0f, FLinearColor(0.45f, 0.33f, 0.18f, 1.0f), 1.0f);
		return SNew(SBorder)
			.BorderImage(&Cap)
			.Padding(FMargin(7.0f, 1.0f))
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				.ColorAndOpacity(FLinearColor(0.16f, 0.11f, 0.06f, 1.0f))
				.Text(FText::FromString(Name))
			];
	}

	TSharedRef<SWidget> Hints(TFunction<TArray<FString>()> Pairs)
	{
		return SNew(SHints, MoveTemp(Pairs));
	}

	TSharedRef<SWidget> Title(TFunction<FString()> Text, int32 Size)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Font(TitleFont(Size))
				.ColorAndOpacity(Gold)
				.ShadowOffset(FVector2D(0.0f, 1.5f))
				.ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f))
				.Text_Lambda([Text]() { return FText::FromString(Text ? Text() : FString()); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 5.0f, 0.0f, 10.0f))
			[
				SNew(SBox).HeightOverride(1.5f)[SNew(SImage).Image(Rule())]
			];
	}
}
