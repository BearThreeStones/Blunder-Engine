export type PathLookupKind =
  | 'entity'
  | 'group'
  | 'groupNoDiag'
  | 'asset:video'
  | 'asset:image'
  | 'audio'
  | 'guid'
  | 'clip'
  | 'animState';

export interface StringLiteralAtOffset {
  value: string;
  /** Offset of the first character inside quotes. */
  contentStart: number;
  /** Offset just after the last character inside quotes (at closing quote). */
  contentEnd: number;
  isVerbatim: boolean;
}

export interface CallSiteContext {
  kind: PathLookupKind;
  receiver: string;
  method: string;
  argIndex: number;
  confidence: 'high' | 'heuristic';
  allowEmpty?: boolean;
  diagnosticCode?: 'BLND-PATH001' | 'BLND-PATH002' | 'BLND-PATH003' | 'BLND-PATH004';
}

export interface ScannedCallSite {
  callSite: CallSiteContext;
  value: string;
  startOffset: number;
  endOffset: number;
  isVerbatim: boolean;
}

interface RawLiteral {
  value: string;
  tokenStart: number;
  contentStart: number;
  contentEnd: number;
  isVerbatim: boolean;
  isInterpolated: boolean;
}

/**
 * Replaces `//...` and `/*...*\/` comments with spaces (preserving `\n`/`\r`)
 * while leaving string literals intact so offsets match the original document.
 */
export function stripCommentsPreservingPositions(text: string): string {
  const chars = text.split('');
  const len = chars.length;
  let i = 0;

  while (i < len) {
    const ch = chars[i];
    const next = i + 1 < len ? chars[i + 1] : '';

    // Verbatim string @"..." or $@"..." or @$"..."
    if (
      (ch === '@' && next === '"') ||
      ((ch === '$' && next === '@' && chars[i + 2] === '"') ||
        (ch === '@' && next === '$' && chars[i + 2] === '"'))
    ) {
      i += ch === '@' && next === '"' ? 2 : 3;
      while (i < len) {
        if (chars[i] === '"') {
          if (i + 1 < len && chars[i + 1] === '"') {
            i += 2;
            continue;
          }
          i++;
          break;
        }
        i++;
      }
      continue;
    }

    // Regular or interpolated string "..." / $"..."
    if (ch === '"' || (ch === '$' && next === '"')) {
      i += ch === '"' ? 1 : 2;
      while (i < len) {
        if (chars[i] === '\\') {
          i += 2;
          continue;
        }
        if (chars[i] === '"') {
          i++;
          break;
        }
        i++;
      }
      continue;
    }

    // Line comment
    if (ch === '/' && next === '/') {
      chars[i] = ' ';
      chars[i + 1] = ' ';
      i += 2;
      while (i < len && chars[i] !== '\n' && chars[i] !== '\r') {
        chars[i] = ' ';
        i++;
      }
      continue;
    }

    // Block comment
    if (ch === '/' && next === '*') {
      chars[i] = ' ';
      chars[i + 1] = ' ';
      i += 2;
      while (i < len) {
        if (chars[i] === '*' && i + 1 < len && chars[i + 1] === '/') {
          chars[i] = ' ';
          chars[i + 1] = ' ';
          i += 2;
          break;
        }
        if (chars[i] !== '\n' && chars[i] !== '\r') {
          chars[i] = ' ';
        }
        i++;
      }
      continue;
    }

    i++;
  }

  return chars.join('');
}

function unescapeRegular(raw: string): string {
  return raw.replace(/\\(.)/g, (_, ch: string) => {
    switch (ch) {
      case 'n':
        return '\n';
      case 'r':
        return '\r';
      case 't':
        return '\t';
      case '\\':
        return '\\';
      case '"':
        return '"';
      default:
        return ch;
    }
  });
}

function unescapeVerbatim(raw: string): string {
  return raw.replace(/""/g, '"');
}

function scanAllStringLiterals(cleanText: string): RawLiteral[] {
  const literals: RawLiteral[] = [];
  const len = cleanText.length;
  let i = 0;

  while (i < len) {
    const ch = cleanText[i];
    const next = i + 1 < len ? cleanText[i + 1] : '';
    const third = i + 2 < len ? cleanText[i + 2] : '';

    // Skip char literals like '"'
    if (ch === "'") {
      i++;
      while (i < len) {
        if (cleanText[i] === '\\') {
          i += 2;
          continue;
        }
        if (cleanText[i] === "'") {
          i++;
          break;
        }
        i++;
      }
      continue;
    }

    const isVerbatimInterp =
      (ch === '$' && next === '@' && third === '"') ||
      (ch === '@' && next === '$' && third === '"');
    const isVerbatim = !isVerbatimInterp && ch === '@' && next === '"';
    const isInterp = !isVerbatimInterp && ch === '$' && next === '"';
    const isRegular = !isVerbatimInterp && !isVerbatim && !isInterp && ch === '"';

    if (isVerbatimInterp || isVerbatim || isInterp || isRegular) {
      const tokenStart = i;
      const prefixLen = isVerbatimInterp ? 3 : isVerbatim || isInterp ? 2 : 1;
      const contentStart = i + prefixLen;
      i = contentStart;
      let closed = false;

      if (isVerbatim || isVerbatimInterp) {
        while (i < len) {
          if (cleanText[i] === '"') {
            if (i + 1 < len && cleanText[i + 1] === '"') {
              i += 2;
              continue;
            }
            closed = true;
            break;
          }
          i++;
        }
      } else {
        while (i < len) {
          if (cleanText[i] === '\\') {
            i += 2;
            continue;
          }
          if (cleanText[i] === '"') {
            closed = true;
            break;
          }
          if (cleanText[i] === '\n' || cleanText[i] === '\r') {
            break;
          }
          i++;
        }
      }

      const contentEnd = i;
      const raw = cleanText.slice(contentStart, contentEnd);
      const value = isVerbatim || isVerbatimInterp ? unescapeVerbatim(raw) : unescapeRegular(raw);
      literals.push({
        value,
        tokenStart,
        contentStart,
        contentEnd,
        isVerbatim: isVerbatim || isVerbatimInterp,
        isInterpolated: isInterp || isVerbatimInterp,
      });

      if (closed) {
        i++;
      }
      continue;
    }

    i++;
  }

  return literals;
}

export function extractStringLiteralAtOffset(
  text: string,
  offset: number
): StringLiteralAtOffset | undefined {
  const clean = stripCommentsPreservingPositions(text);
  const literals = scanAllStringLiterals(clean);
  for (const lit of literals) {
    if (lit.isInterpolated) {
      continue;
    }
    if (offset >= lit.contentStart && offset <= lit.contentEnd) {
      return {
        value: lit.value,
        contentStart: lit.contentStart,
        contentEnd: lit.contentEnd,
        isVerbatim: lit.isVerbatim,
      };
    }
  }
  return undefined;
}

function isIdentChar(ch: string): boolean {
  return /[A-Za-z0-9_]/.test(ch);
}

function readIdentifierBackward(text: string, endExclusive: number): { name: string; start: number } | undefined {
  let i = endExclusive;
  while (i > 0 && /\s/.test(text[i - 1])) {
    i--;
  }
  const end = i;
  while (i > 0 && isIdentChar(text[i - 1])) {
    i--;
  }
  if (i === end) {
    return undefined;
  }
  return { name: text.slice(i, end), start: i };
}

function classifyMethodArg(receiver: string, method: string, argIndex: number): CallSiteContext | undefined {
  // High-confidence static Blunder.Api methods
  if (receiver === 'ObjectHandle' && method === 'Find' && argIndex === 0) {
    return {
      kind: 'entity',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      diagnosticCode: 'BLND-PATH002',
    };
  }
  if (receiver === 'WorldContent' && method === 'ShowLabel' && argIndex === 0) {
    return {
      kind: 'entity',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      diagnosticCode: 'BLND-PATH002',
    };
  }
  if (
    (receiver === 'ObjectHandle' || receiver === 'Physics') &&
    method === 'FindObjectsInGroup' &&
    argIndex === 0
  ) {
    return {
      kind: 'group',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      diagnosticCode: 'BLND-PATH003',
    };
  }
  if (receiver === 'WalkMotion' && method === 'FirstInGroup' && argIndex === 0) {
    return {
      kind: 'group',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      diagnosticCode: 'BLND-PATH003',
    };
  }
  if (receiver === 'LeashSim' && method === 'SetDefaultGroups' && (argIndex === 0 || argIndex === 1)) {
    return {
      kind: 'group',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      diagnosticCode: 'BLND-PATH003',
    };
  }
  if (receiver === 'PlayShell' && method === 'PlayVideo' && argIndex === 0) {
    return {
      kind: 'asset:video',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      diagnosticCode: 'BLND-PATH001',
    };
  }
  if (receiver === 'PlayShell' && method === 'SetWorldPrompt' && argIndex === 2) {
    return {
      kind: 'asset:image',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      allowEmpty: true,
      diagnosticCode: 'BLND-PATH001',
    };
  }
  if (receiver === 'PlayHud' && method === 'SetImage' && argIndex === 1) {
    return {
      kind: 'asset:image',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      allowEmpty: true,
      diagnosticCode: 'BLND-PATH001',
    };
  }
  if (receiver === 'PlayShell' && method === 'PlayClip' && argIndex === 0) {
    return {
      kind: 'audio',
      receiver,
      method,
      argIndex,
      confidence: 'high',
      diagnosticCode: 'BLND-PATH004',
    };
  }

  // Instance methods (heuristic — IntelliSense/Hover/Definition only, no noisy diagnostics)
  if ((method === 'IsInGroup' || method === 'AddGroup' || method === 'RemoveGroup') && argIndex === 0) {
    return {
      kind: 'groupNoDiag',
      receiver,
      method,
      argIndex,
      confidence: 'heuristic',
    };
  }
  if ((method === 'Play' || method === 'RequestOneShot' || method === 'FireSameName') && argIndex === 0) {
    return {
      kind: 'clip',
      receiver,
      method,
      argIndex,
      confidence: 'heuristic',
    };
  }
  if (method === 'SetSlot' && argIndex === 1) {
    return {
      kind: 'clip',
      receiver,
      method,
      argIndex,
      confidence: 'heuristic',
    };
  }
  if ((method === 'Travel' || method === 'Start') && argIndex === 0) {
    return {
      kind: 'animState',
      receiver,
      method,
      argIndex,
      confidence: 'heuristic',
    };
  }

  return undefined;
}

function isBehaviourClipNameInitializer(cleanText: string, literalStart: number): boolean {
  // Look back up to 240 chars within the current member declaration only.
  const windowStart = Math.max(0, literalStart - 240);
  const before = cleanText.slice(windowStart, literalStart);
  const eqIdx = before.lastIndexOf('=');
  if (eqIdx < 0) {
    return false;
  }
  // Ensure only whitespace between '=' and literalStart
  if (before.slice(eqIdx + 1).trim().length > 0) {
    return false;
  }
  let head = before.slice(0, eqIdx);
  const boundaryIdx = Math.max(head.lastIndexOf(';'), head.lastIndexOf('{'), head.lastIndexOf('}'));
  if (boundaryIdx >= 0) {
    head = head.slice(boundaryIdx + 1);
  }
  return /\[\s*BehaviourClipName(?:Attribute)?\s*(?:\(\s*\))?\s*\]/.test(head);
}

function isAssetGuidAssignment(cleanText: string, literalStart: number): { receiver: string } | undefined {
  const windowStart = Math.max(0, literalStart - 160);
  const before = cleanText.slice(windowStart, literalStart);
  const match = before.match(/([A-Za-z0-9_)\]]+)\s*\.\s*AssetGuid\s*=\s*$/);
  if (!match) {
    return undefined;
  }
  return { receiver: match[1] };
}

export function classifyCallSite(cleanText: string, literalStart: number): CallSiteContext | undefined {
  // 1) Property assignment: *.AssetGuid = "..."
  const guidAssign = isAssetGuidAssignment(cleanText, literalStart);
  if (guidAssign) {
    return {
      kind: 'guid',
      receiver: guidAssign.receiver,
      method: 'AssetGuid',
      argIndex: 0,
      confidence: 'heuristic',
    };
  }

  // 2) [BehaviourClipName] field/property initializer
  if (isBehaviourClipNameInitializer(cleanText, literalStart)) {
    return {
      kind: 'clip',
      receiver: '[BehaviourClipName]',
      method: 'initializer',
      argIndex: 0,
      confidence: 'heuristic',
    };
  }

  // 3) Walk backwards across up to 512 chars / 10 lines to find enclosing method call '(' and argIndex
  const minPos = Math.max(0, literalStart - 512);
  let depthParen = 0;
  let depthBrace = 0;
  let depthBracket = 0;
  let argIndex = 0;
  let newlineCount = 0;
  let inString = false;
  let i = literalStart - 1;

  // Ensure the literal is directly a call argument (skip whitespace & optional named arg `name:`)
  while (i >= minPos && /\s/.test(cleanText[i])) {
    if (cleanText[i] === '\n') newlineCount++;
    i--;
  }
  if (i >= minPos && cleanText[i] === ':') {
    i--;
    while (i >= minPos && isIdentChar(cleanText[i])) {
      i--;
    }
    while (i >= minPos && /\s/.test(cleanText[i])) {
      if (cleanText[i] === '\n') newlineCount++;
      i--;
    }
  }
  // If immediately preceded by something other than '(' or ',', this string is inside a larger expression
  if (i < minPos || (cleanText[i] !== '(' && cleanText[i] !== ',')) {
    return undefined;
  }

  while (i >= minPos && newlineCount <= 10) {
    const ch = cleanText[i];
    if (ch === '\n') {
      newlineCount++;
    }

    if (inString) {
      if (ch === '"') {
        let backslashes = 0;
        let j = i - 1;
        while (j >= 0 && cleanText[j] === '\\') {
          backslashes++;
          j--;
        }
        if (backslashes % 2 === 0) {
          inString = false;
        }
      }
      i--;
      continue;
    }

    if (ch === '"') {
      inString = true;
      i--;
      continue;
    }

    if (ch === ')') {
      depthParen++;
    } else if (ch === '(') {
      if (depthParen === 0 && depthBrace === 0 && depthBracket === 0) {
        const methodIdent = readIdentifierBackward(cleanText, i);
        if (!methodIdent) {
          return undefined;
        }
        let dotPos = methodIdent.start;
        while (dotPos > 0 && /\s/.test(cleanText[dotPos - 1])) {
          dotPos--;
        }
        if (dotPos > 0 && cleanText[dotPos - 1] === '.') {
          const receiverIdent = readIdentifierBackward(cleanText, dotPos - 1);
          const receiver = receiverIdent?.name ?? '';
          return classifyMethodArg(receiver, methodIdent.name, argIndex);
        }
        return undefined;
      }
      depthParen--;
    } else if (ch === '}') {
      depthBrace++;
    } else if (ch === '{') {
      if (depthBrace === 0) {
        return undefined;
      }
      depthBrace--;
    } else if (ch === ']') {
      depthBracket++;
    } else if (ch === '[') {
      if (depthBracket === 0) {
        return undefined;
      }
      depthBracket--;
    } else if (ch === ',' && depthParen === 0 && depthBrace === 0 && depthBracket === 0) {
      argIndex++;
    } else if (ch === ';' && depthParen === 0 && depthBrace === 0) {
      return undefined;
    }

    i--;
  }

  return undefined;
}

export function scanDocumentCallSites(text: string): ScannedCallSite[] {
  const clean = stripCommentsPreservingPositions(text);
  const literals = scanAllStringLiterals(clean);
  const results: ScannedCallSite[] = [];

  for (const lit of literals) {
    if (lit.isInterpolated) {
      continue;
    }
    const callSite = classifyCallSite(clean, lit.tokenStart);
    if (!callSite) {
      continue;
    }
    results.push({
      callSite,
      value: lit.value,
      startOffset: lit.contentStart,
      endOffset: lit.contentEnd,
      isVerbatim: lit.isVerbatim,
    });
  }

  return results;
}

/**
 * Extracts same-file `const string Name = "value";` declarations so Hover /
 * Go to Definition can resolve constant string references passed into Blunder API calls.
 */
export function extractLocalStringConsts(text: string): Map<string, { value: string; valueStart: number; valueEnd: number }> {
  const clean = stripCommentsPreservingPositions(text);
  const map = new Map<string, { value: string; valueStart: number; valueEnd: number }>();
  const regex = /\bconst\s+string\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(@?)"((?:""|\\.|[^"\\])*)"/g;
  let match: RegExpExecArray | null;
  while ((match = regex.exec(clean)) !== null) {
    const isVerbatim = match[2] === '@';
    const raw = match[3];
    const value = isVerbatim ? unescapeVerbatim(raw) : unescapeRegular(raw);
    const quoteIdx = clean.indexOf('"', match.index);
    map.set(match[1], {
      value,
      valueStart: quoteIdx + 1,
      valueEnd: quoteIdx + 1 + raw.length,
    });
  }
  return map;
}

export function getLiteralOrConstContextAtOffset(
  text: string,
  offset: number
): { callSite: CallSiteContext; value: string; startOffset: number; endOffset: number } | undefined {
  const clean = stripCommentsPreservingPositions(text);
  const literals = scanAllStringLiterals(clean);
  for (const lit of literals) {
    if (lit.isInterpolated) {
      continue;
    }
    if (offset >= lit.contentStart && offset <= lit.contentEnd) {
      const callSite = classifyCallSite(clean, lit.tokenStart);
      if (!callSite) {
        return undefined;
      }
      return {
        callSite,
        value: lit.value,
        startOffset: lit.contentStart,
        endOffset: lit.contentEnd,
      };
    }
  }

  // Fallback: check if cursor sits on a same-file const string identifier inside a Blunder API call.
  let start = offset;
  while (start > 0 && isIdentChar(clean[start - 1])) {
    start--;
  }
  let end = offset;
  while (end < clean.length && isIdentChar(clean[end])) {
    end++;
  }
  if (end > start) {
    const ident = clean.slice(start, end);
    const consts = extractLocalStringConsts(text);
    const entry = consts.get(ident);
    if (entry) {
      const callSite = classifyCallSite(clean, start);
      if (callSite) {
        return {
          callSite,
          value: entry.value,
          startOffset: start,
          endOffset: end,
        };
      }
    }
  }

  return undefined;
}
