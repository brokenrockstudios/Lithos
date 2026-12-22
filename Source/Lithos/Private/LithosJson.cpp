// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosJson.h"

const FRockJsonNode* FRockJsonNode::FindField(const FString& Key) const
{
	const int32 Index = FindFieldIndex(Key);
	return Index == INDEX_NONE ? nullptr : &Items[Index];
}

int32 FRockJsonNode::FindFieldIndex(const FString& Key) const
{
	return Type == EType::Object ? Keys.IndexOfByPredicate([&Key](const FString& Existing) { return Existing.Equals(Key, ESearchCase::CaseSensitive); }) : INDEX_NONE;
}

const TCHAR* FRockJsonNode::TypeName(EType Type)
{
	switch (Type)
	{
	case EType::Null: return TEXT("null");
	case EType::Bool: return TEXT("bool");
	case EType::Number: return TEXT("number");
	case EType::String: return TEXT("string");
	case EType::Array: return TEXT("array");
	default: return TEXT("object");
	}
}

void FRockJsonNode::RemoveField(const FString& Key)
{
	const int32 Index = FindFieldIndex(Key);
	if (Index != INDEX_NONE)
	{
		Keys.RemoveAt(Index);
		Items.RemoveAt(Index);
		if (KeyBegins.IsValidIndex(Index))
		{
			KeyBegins.RemoveAt(Index);
		}
	}
}

void FRockJsonNode::SetField(const FString& Key, const FRockJsonNode& Value)
{
	const int32 Index = FindFieldIndex(Key);
	if (Index != INDEX_NONE)
	{
		Items[Index] = Value;
	}
	else
	{
		Keys.Add(Key);
		Items.Add(Value);
		KeyBegins.Reset(); // the positions no longer line up with the fields
	}
}

namespace Lithos
{
	void MergeJson(FRockJsonNode& Base, const FRockJsonNode& Over)
	{
		if (Base.IsObject() && Over.IsObject())
		{
			for (int32 i = 0; i < Over.Keys.Num(); ++i)
			{
				const int32 Existing = Base.FindFieldIndex(Over.Keys[i]);
				if (Existing != INDEX_NONE)
				{
					MergeJson(Base.Items[Existing], Over.Items[i]);
				}
				else
				{
					Base.Keys.Add(Over.Keys[i]);
					Base.Items.Add(Over.Items[i]);
					Base.KeyBegins.Reset();
				}
			}
			return;
		}
		Base = Over;
	}

	namespace LithosJsonPrivate
	{
		class FJsoncParser
		{
		public:
			FJsoncParser(const FString& InText, FName InFile, TArray<FLithosError>& InErrors)
				: Text(InText), File(InFile), Errors(InErrors) {}

			bool Parse(FRockJsonNode& Out)
			{
				SkipTrivia();
				if (bFailed)
				{
					return false;
				}
				if (Peek() != TEXT('{'))
				{
					Fail(TEXT("the file must contain one JSON object"));
					return false;
				}
				ParseValue(Out, 0);
				if (bFailed)
				{
					return false;
				}
				SkipTrivia();
				if (!bFailed && Pos < Text.Len())
				{
					Fail(TEXT("unexpected text after the closing brace"));
				}
				return !bFailed && !bDuplicate;
			}

		private:
			const FString& Text;
			FName File;
			TArray<FLithosError>& Errors;
			int32 Pos = 0;
			int32 Line = 1;
			bool bFailed = false;
			bool bDuplicate = false;

			TCHAR Peek(int32 Ahead = 0) const { return Pos + Ahead < Text.Len() ? Text[Pos + Ahead] : TEXT('\0'); }

			void Advance()
			{
				if (Peek() == TEXT('\n'))
				{
					++Line;
				}
				++Pos;
			}

			void AddError(const FString& Message, int32 AtLine)
			{
				FLithosError& Error = Errors.AddDefaulted_GetRef();
				Error.File = File.ToString();
				Error.Line = AtLine;
				Error.Message = Message;
			}

			void Fail(const FString& Message)
			{
				if (!bFailed)
				{
					AddError(Message, Line);
				}
				bFailed = true;
			}

			/** Skips whitespace and comments. */
			void SkipTrivia()
			{
				while (!bFailed && Pos < Text.Len())
				{
					const TCHAR C = Peek();
					if (C == TEXT(' ') || C == TEXT('\t') || C == TEXT('\r') || C == TEXT('\n') || C == 0xFEFF)
					{
						Advance();
					}
					else if (C == TEXT('/') && Peek(1) == TEXT('/'))
					{
						while (Pos < Text.Len() && Peek() != TEXT('\n'))
						{
							Advance();
						}
					}
					else if (C == TEXT('/') && Peek(1) == TEXT('*'))
					{
						const int32 StartLine = Line;
						Advance();
						Advance();
						while (Pos < Text.Len() && !(Peek() == TEXT('*') && Peek(1) == TEXT('/')))
						{
							Advance();
						}
						if (Pos >= Text.Len())
						{
							AddError(TEXT("unterminated block comment"), StartLine);
							bFailed = true;
							return;
						}
						Advance();
						Advance();
					}
					else
					{
						return;
					}
				}
			}

			void ParseValue(FRockJsonNode& Out, int32 Depth)
			{
				SkipTrivia();
				if (bFailed)
				{
					return;
				}
				Out.File = File;
				Out.Line = Line;
				Out.Begin = Pos;
				ParseValueBody(Out, Depth);
				Out.End = Pos;
			}

			void ParseValueBody(FRockJsonNode& Out, int32 Depth)
			{
				const TCHAR C = Peek();
				if (C == TEXT('{'))
				{
					ParseObject(Out, Depth);
				}
				else if (C == TEXT('['))
				{
					ParseArray(Out, Depth);
				}
				else if (C == TEXT('"'))
				{
					Out.Type = FRockJsonNode::EType::String;
					ParseString(Out.String);
				}
				else if (C == TEXT('-') || (C >= TEXT('0') && C <= TEXT('9')))
				{
					ParseNumber(Out);
				}
				else if (MatchWord(TEXT("true")))
				{
					Out.Type = FRockJsonNode::EType::Bool;
					Out.bBool = true;
				}
				else if (MatchWord(TEXT("false")))
				{
					Out.Type = FRockJsonNode::EType::Bool;
					Out.bBool = false;
				}
				else if (MatchWord(TEXT("null")))
				{
					Out.Type = FRockJsonNode::EType::Null;
				}
				else
				{
					Fail(Pos >= Text.Len() ? FString(TEXT("unexpected end of file")) : FString::Printf(TEXT("unexpected character '%c'"), C));
				}
			}

			bool MatchWord(const TCHAR* Word)
			{
				const int32 Len = FCString::Strlen(Word);
				if (FCString::Strncmp(*Text + Pos, Word, Len) != 0)
				{
					return false;
				}
				Pos += Len;
				return true;
			}

			void ParseObject(FRockJsonNode& Out, int32 Depth)
			{
				if (Depth >= MaxJsonDepth)
				{
					Fail(FString::Printf(TEXT("nesting deeper than %d levels"), MaxJsonDepth));
					return;
				}
				Out.Type = FRockJsonNode::EType::Object;
				Advance(); // {
				while (true)
				{
					SkipTrivia();
					if (bFailed)
					{
						return;
					}
					if (Peek() == TEXT('}'))
					{
						Advance();
						return;
					}
					if (Peek() != TEXT('"'))
					{
						Fail(TEXT("expected a quoted field name or '}'"));
						return;
					}
					const int32 KeyLine = Line;
					const int32 KeyBegin = Pos;
					FString Key;
					if (!ParseString(Key))
					{
						return;
					}
					SkipTrivia();
					if (Peek() != TEXT(':'))
					{
						Fail(FString::Printf(TEXT("expected ':' after field \"%s\""), *Key));
						return;
					}
					Advance();
					FRockJsonNode Value;
					ParseValue(Value, Depth + 1);
					if (bFailed)
					{
						return;
					}
					if (Out.Keys.ContainsByPredicate([&Key](const FString& Existing) { return Existing.Equals(Key, ESearchCase::CaseSensitive); }))
					{
						AddError(FString::Printf(TEXT("duplicate field \"%s\""), *Key), KeyLine);
						bDuplicate = true;
					}
					else
					{
						Out.Keys.Add(Key);
						Out.KeyBegins.Add(KeyBegin);
						Out.Items.Add(MoveTemp(Value));
					}
					SkipTrivia();
					if (Peek() == TEXT(','))
					{
						Advance();
					}
					else if (Peek() != TEXT('}'))
					{
						Fail(TEXT("expected ',' or '}'"));
						return;
					}
				}
			}

			void ParseArray(FRockJsonNode& Out, int32 Depth)
			{
				if (Depth >= MaxJsonDepth)
				{
					Fail(FString::Printf(TEXT("nesting deeper than %d levels"), MaxJsonDepth));
					return;
				}
				Out.Type = FRockJsonNode::EType::Array;
				Advance(); // [
				while (true)
				{
					SkipTrivia();
					if (bFailed)
					{
						return;
					}
					if (Peek() == TEXT(']'))
					{
						Advance();
						return;
					}
					FRockJsonNode Item;
					ParseValue(Item, Depth + 1);
					if (bFailed)
					{
						return;
					}
					Out.Items.Add(MoveTemp(Item));
					SkipTrivia();
					if (Peek() == TEXT(','))
					{
						Advance();
					}
					else if (Peek() != TEXT(']'))
					{
						Fail(TEXT("expected ',' or ']'"));
						return;
					}
				}
			}

			bool ParseString(FString& Out)
			{
				const int32 StartLine = Line;
				Advance(); // opening quote
				while (true)
				{
					if (Pos >= Text.Len() || Peek() == TEXT('\n'))
					{
						AddError(TEXT("unterminated string"), StartLine);
						bFailed = true;
						return false;
					}
					const TCHAR C = Peek();
					if (C == TEXT('"'))
					{
						Advance();
						return true;
					}
					if (C != TEXT('\\'))
					{
						Out.AppendChar(C);
						Advance();
						continue;
					}
					Advance();
					const TCHAR E = Peek();
					Advance();
					switch (E)
					{
					case TEXT('"'): Out.AppendChar(TEXT('"')); break;
					case TEXT('\\'): Out.AppendChar(TEXT('\\')); break;
					case TEXT('/'): Out.AppendChar(TEXT('/')); break;
					case TEXT('b'): Out.AppendChar(TEXT('\b')); break;
					case TEXT('f'): Out.AppendChar(TEXT('\f')); break;
					case TEXT('n'): Out.AppendChar(TEXT('\n')); break;
					case TEXT('r'): Out.AppendChar(TEXT('\r')); break;
					case TEXT('t'): Out.AppendChar(TEXT('\t')); break;
					case TEXT('u'):
					{
						uint32 Code = 0;
						for (int32 i = 0; i < 4; ++i)
						{
							const TCHAR H = Peek();
							if (!FChar::IsHexDigit(H))
							{
								Fail(TEXT("bad \\u escape"));
								return false;
							}
							Code = Code * 16 + FParse::HexDigit(H);
							Advance();
						}
						Out.AppendChar(static_cast<TCHAR>(Code));
						break;
					}
					default:
						Fail(FString::Printf(TEXT("bad escape '\\%c'"), E));
						return false;
					}
				}
			}

			void ParseNumber(FRockJsonNode& Out)
			{
				const int32 Start = Pos;
				if (Peek() == TEXT('-'))
				{
					Advance();
				}
				while (FChar::IsDigit(Peek()))
				{
					Advance();
				}
				if (Peek() == TEXT('.'))
				{
					Advance();
					while (FChar::IsDigit(Peek()))
					{
						Advance();
					}
				}
				if (Peek() == TEXT('e') || Peek() == TEXT('E'))
				{
					Advance();
					if (Peek() == TEXT('+') || Peek() == TEXT('-'))
					{
						Advance();
					}
					while (FChar::IsDigit(Peek()))
					{
						Advance();
					}
				}
				const FString Token = Text.Mid(Start, Pos - Start);
				if (!FChar::IsDigit(Token[Token.Len() - 1]) || !FChar::IsDigit(Token[Token.StartsWith(TEXT("-")) ? 1 : 0]))
				{
					Fail(FString::Printf(TEXT("bad number '%s'"), *Token));
					return;
				}
				Out.Type = FRockJsonNode::EType::Number;
				Out.Number = FCString::Atod(*Token);
			}
		};
	}
	using namespace LithosJsonPrivate;

	bool ParseJsonc(const FString& Text, FName File, FRockJsonNode& OutRoot, TArray<FLithosError>& OutErrors)
	{
		FRockJsonNode Parsed;
		FJsoncParser Parser(Text, File, OutErrors);
		if (!Parser.Parse(Parsed))
		{
			return false;
		}
		OutRoot = MoveTemp(Parsed);
		return true;
	}
}

namespace Lithos
{
	namespace LithosJsonPrivate
	{
		FString Quote(const FString& In)
		{
			FString Out = TEXT("\"");
			for (const TCHAR C : In)
			{
				switch (C)
				{
				case TEXT('"'): Out += TEXT("\\\""); break;
				case TEXT('\\'): Out += TEXT("\\\\"); break;
				case TEXT('\n'): Out += TEXT("\\n"); break;
				case TEXT('\r'): Out += TEXT("\\r"); break;
				case TEXT('\t'): Out += TEXT("\\t"); break;
				default: Out.AppendChar(C); break;
				}
			}
			return Out + TEXT("\"");
		}

		void AppendNode(const FRockJsonNode& Node, int32 Depth, FString& Out)
		{
			const FString Indent = FString::ChrN(Depth + 1, TEXT('\t'));
			const FString Closing = FString::ChrN(Depth, TEXT('\t'));
			switch (Node.Type)
			{
			case FRockJsonNode::EType::Null:
				Out += TEXT("null");
				break;
			case FRockJsonNode::EType::Bool:
				Out += Node.bBool ? TEXT("true") : TEXT("false");
				break;
			case FRockJsonNode::EType::Number:
				Out += FString::SanitizeFloat(Node.Number, 0);
				break;
			case FRockJsonNode::EType::String:
				Out += Quote(Node.String);
				break;
			case FRockJsonNode::EType::Array:
				if (Node.Items.IsEmpty())
				{
					Out += TEXT("[]");
					break;
				}
				Out += TEXT("[\n");
				for (int32 i = 0; i < Node.Items.Num(); ++i)
				{
					Out += Indent;
					AppendNode(Node.Items[i], Depth + 1, Out);
					Out += i + 1 < Node.Items.Num() ? TEXT(",\n") : TEXT("\n");
				}
				Out += Closing + TEXT("]");
				break;
			case FRockJsonNode::EType::Object:
				if (Node.Items.IsEmpty())
				{
					Out += TEXT("{}");
					break;
				}
				Out += TEXT("{\n");
				for (int32 i = 0; i < Node.Items.Num(); ++i)
				{
					Out += Indent + Quote(Node.Keys[i]) + TEXT(": ");
					AppendNode(Node.Items[i], Depth + 1, Out);
					Out += i + 1 < Node.Items.Num() ? TEXT(",\n") : TEXT("\n");
				}
				Out += Closing + TEXT("}");
				break;
			}
		}
	}
	using namespace LithosJsonPrivate;

	FString ToJsonText(const FRockJsonNode& Node)
	{
		FString Out;
		AppendNode(Node, 0, Out);
		return Out;
	}
}
