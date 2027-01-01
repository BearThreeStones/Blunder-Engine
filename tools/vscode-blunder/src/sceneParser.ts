export interface LocatedString {
  value: string;
  line: number;
  col: number;
}

export interface ParsedBehaviourRef {
  type: string;
  id?: number;
  line: number;
  col: number;
}

export interface ParsedClipRef {
  name: string;
  guid: string;
  line: number;
  col: number;
}

export interface ParsedEntity {
  name: string;
  nameLine: number;
  nameCol: number;
  active: boolean;
  parent?: string;
  hierarchyPath: string;
  mesh?: string;
  groups: LocatedString[];
  behaviours: ParsedBehaviourRef[];
  clips: ParsedClipRef[];
  animStates: LocatedString[];
  components: string[];
}

export interface ParsedScene {
  filePath: string;
  guid?: string;
  entities: ParsedEntity[];
  parseError?: string;
}

const KNOWN_COMPONENT_KEYS = new Set([
  'camera',
  'cameraFollow',
  'tether',
  'leash',
  'light',
  'fog',
  'environment',
  'collider',
  'characterController',
  'hasSkeleton',
  'skeletonModifiers',
]);

class JsonScanner {
  private pos = 0;
  private line = 0;
  private col = 0;
  private readonly len: number;

  constructor(private readonly text: string) {
    this.len = text.length;
  }

  public getPosition(): { line: number; col: number } {
    return { line: this.line, col: this.col };
  }

  private advance(): string {
    const ch = this.text[this.pos++];
    if (ch === '\n') {
      this.line++;
      this.col = 0;
    } else if (ch === '\r') {
      if (this.pos < this.len && this.text[this.pos] === '\n') {
        this.pos++;
      }
      this.line++;
      this.col = 0;
      return '\n';
    } else {
      this.col++;
    }
    return ch;
  }

  public skipWhitespace(): void {
    while (this.pos < this.len) {
      const code = this.text.charCodeAt(this.pos);
      if (code === 32 || code === 9 || code === 10 || code === 13) {
        this.advance();
      } else {
        break;
      }
    }
  }

  public peek(): string | undefined {
    return this.pos < this.len ? this.text[this.pos] : undefined;
  }

  public expectChar(expected: string): boolean {
    this.skipWhitespace();
    if (this.peek() !== expected) {
      return false;
    }
    this.advance();
    return true;
  }

  public readString(): LocatedString | undefined {
    this.skipWhitespace();
    if (this.peek() !== '"') {
      return undefined;
    }
    const startLine = this.line;
    const startCol = this.col + 1;
    this.advance(); // opening quote

    let result = '';
    while (this.pos < this.len) {
      const ch = this.text[this.pos];
      if (ch === '"') {
        this.advance();
        return { value: result, line: startLine, col: startCol };
      }
      if (ch === '\\') {
        this.advance();
        if (this.pos >= this.len) {
          return undefined;
        }
        const esc = this.advance();
        switch (esc) {
          case '"':
            result += '"';
            break;
          case '\\':
            result += '\\';
            break;
          case '/':
            result += '/';
            break;
          case 'b':
            result += '\b';
            break;
          case 'f':
            result += '\f';
            break;
          case 'n':
            result += '\n';
            break;
          case 'r':
            result += '\r';
            break;
          case 't':
            result += '\t';
            break;
          case 'u': {
            const hex = this.text.slice(this.pos, this.pos + 4);
            if (/^[0-9a-fA-F]{4}$/.test(hex)) {
              result += String.fromCharCode(parseInt(hex, 16));
              for (let i = 0; i < 4; i++) {
                this.advance();
              }
            }
            break;
          }
          default:
            result += esc;
            break;
        }
      } else {
        result += this.advance();
      }
    }
    return undefined;
  }

  public readPrimitiveRaw(): string | undefined {
    this.skipWhitespace();
    const start = this.pos;
    while (this.pos < this.len) {
      const ch = this.text[this.pos];
      if (ch === ',' || ch === '}' || ch === ']' || ch === ' ' || ch === '\t' || ch === '\n' || ch === '\r') {
        break;
      }
      this.advance();
    }
    if (this.pos === start) {
      return undefined;
    }
    return this.text.slice(start, this.pos);
  }

  public skipStringFast(): boolean {
    if (this.peek() !== '"') {
      return false;
    }
    this.pos++;
    this.col++;
    while (this.pos < this.len) {
      const code = this.text.charCodeAt(this.pos);
      if (code === 34) {
        // '"'
        this.pos++;
        this.col++;
        return true;
      }
      if (code === 92) {
        // '\\'
        this.pos++;
        this.col++;
        if (this.pos < this.len) {
          this.advance();
        }
        continue;
      }
      if (code === 10 || code === 13) {
        this.advance();
        continue;
      }
      this.pos++;
      this.col++;
    }
    return false;
  }

  /**
   * Fast-skips any JSON value (object, array, string, number, boolean, null)
   * without allocating intermediate structures while keeping exact line/col.
   */
  public skipValue(): boolean {
    this.skipWhitespace();
    const ch = this.peek();
    if (ch === undefined) {
      return false;
    }
    if (ch === '"') {
      return this.skipStringFast();
    }
    if (ch === '{' || ch === '[') {
      let depth = 0;
      while (this.pos < this.len) {
        const cur = this.text.charCodeAt(this.pos);
        if (cur === 34) {
          // '"'
          if (!this.skipStringFast()) {
            return false;
          }
          continue;
        }
        if (cur === 123 || cur === 91) {
          // '{' or '['
          depth++;
          this.pos++;
          this.col++;
        } else if (cur === 125 || cur === 93) {
          // '}' or ']'
          depth--;
          this.pos++;
          this.col++;
          if (depth === 0) {
            return true;
          }
        } else if (cur === 10 || cur === 13) {
          this.advance();
        } else {
          this.pos++;
          this.col++;
        }
      }
      return false;
    }
    return this.readPrimitiveRaw() !== undefined;
  }
}

function parseBehavioursArray(scanner: JsonScanner): ParsedBehaviourRef[] {
  const result: ParsedBehaviourRef[] = [];
  if (!scanner.expectChar('[')) {
    scanner.skipValue();
    return result;
  }
  scanner.skipWhitespace();
  if (scanner.peek() === ']') {
    scanner.expectChar(']');
    return result;
  }
  while (true) {
    scanner.skipWhitespace();
    if (scanner.peek() !== '{') {
      if (!scanner.skipValue()) {
        break;
      }
    } else {
      scanner.expectChar('{');
      let typeRef: LocatedString | undefined;
      let idVal: number | undefined;
      scanner.skipWhitespace();
      if (scanner.peek() !== '}') {
        while (true) {
          const key = scanner.readString();
          if (!key || !scanner.expectChar(':')) {
            break;
          }
          if (key.value === 'type') {
            typeRef = scanner.readString();
          } else if (key.value === 'id') {
            const raw = scanner.readPrimitiveRaw();
            if (raw !== undefined) {
              const parsed = Number(raw);
              if (Number.isFinite(parsed)) {
                idVal = parsed;
              }
            }
          } else {
            if (!scanner.skipValue()) {
              break;
            }
          }
          scanner.skipWhitespace();
          if (scanner.peek() === ',') {
            scanner.expectChar(',');
          } else {
            break;
          }
        }
      }
      scanner.expectChar('}');
      if (typeRef) {
        result.push({
          type: typeRef.value,
          id: idVal,
          line: typeRef.line,
          col: typeRef.col,
        });
      }
    }
    scanner.skipWhitespace();
    if (scanner.peek() === ',') {
      scanner.expectChar(',');
    } else {
      break;
    }
  }
  scanner.expectChar(']');
  return result;
}

function parseGroupsArray(scanner: JsonScanner): LocatedString[] {
  const result: LocatedString[] = [];
  if (!scanner.expectChar('[')) {
    scanner.skipValue();
    return result;
  }
  scanner.skipWhitespace();
  if (scanner.peek() === ']') {
    scanner.expectChar(']');
    return result;
  }
  while (true) {
    scanner.skipWhitespace();
    if (scanner.peek() === '"') {
      const str = scanner.readString();
      if (str) {
        result.push(str);
      }
    } else if (!scanner.skipValue()) {
      break;
    }
    scanner.skipWhitespace();
    if (scanner.peek() === ',') {
      scanner.expectChar(',');
    } else {
      break;
    }
  }
  scanner.expectChar(']');
  return result;
}

function parseAnimationPlayer(scanner: JsonScanner): ParsedClipRef[] {
  const clips: ParsedClipRef[] = [];
  if (!scanner.expectChar('{')) {
    scanner.skipValue();
    return clips;
  }
  scanner.skipWhitespace();
  if (scanner.peek() === '}') {
    scanner.expectChar('}');
    return clips;
  }
  while (true) {
    const key = scanner.readString();
    if (!key || !scanner.expectChar(':')) {
      break;
    }
    if (key.value === 'clips') {
      scanner.skipWhitespace();
      if (scanner.peek() === '{') {
        scanner.expectChar('{');
        scanner.skipWhitespace();
        if (scanner.peek() !== '}') {
          while (true) {
            const clipKey = scanner.readString();
            if (!clipKey || !scanner.expectChar(':')) {
              break;
            }
            scanner.skipWhitespace();
            let guid = '';
            if (scanner.peek() === '"') {
              const val = scanner.readString();
              guid = val?.value ?? '';
            } else {
              scanner.skipValue();
            }
            clips.push({
              name: clipKey.value,
              guid,
              line: clipKey.line,
              col: clipKey.col,
            });
            scanner.skipWhitespace();
            if (scanner.peek() === ',') {
              scanner.expectChar(',');
            } else {
              break;
            }
          }
        }
        scanner.expectChar('}');
      } else {
        scanner.skipValue();
      }
    } else {
      if (!scanner.skipValue()) {
        break;
      }
    }
    scanner.skipWhitespace();
    if (scanner.peek() === ',') {
      scanner.expectChar(',');
    } else {
      break;
    }
  }
  scanner.expectChar('}');
  return clips;
}

function parseAnimationTree(scanner: JsonScanner): LocatedString[] {
  const states: LocatedString[] = [];
  if (!scanner.expectChar('{')) {
    scanner.skipValue();
    return states;
  }
  scanner.skipWhitespace();
  if (scanner.peek() === '}') {
    scanner.expectChar('}');
    return states;
  }
  while (true) {
    const key = scanner.readString();
    if (!key || !scanner.expectChar(':')) {
      break;
    }
    if (key.value === 'states') {
      scanner.skipWhitespace();
      if (scanner.peek() === '{') {
        scanner.expectChar('{');
        scanner.skipWhitespace();
        if (scanner.peek() !== '}') {
          while (true) {
            const stateKey = scanner.readString();
            if (!stateKey || !scanner.expectChar(':')) {
              break;
            }
            states.push(stateKey);
            if (!scanner.skipValue()) {
              break;
            }
            scanner.skipWhitespace();
            if (scanner.peek() === ',') {
              scanner.expectChar(',');
            } else {
              break;
            }
          }
        }
        scanner.expectChar('}');
      } else {
        scanner.skipValue();
      }
    } else {
      if (!scanner.skipValue()) {
        break;
      }
    }
    scanner.skipWhitespace();
    if (scanner.peek() === ',') {
      scanner.expectChar(',');
    } else {
      break;
    }
  }
  scanner.expectChar('}');
  return states;
}

function parseEntity(scanner: JsonScanner): ParsedEntity | undefined {
  if (!scanner.expectChar('{')) {
    scanner.skipValue();
    return undefined;
  }

  let nameRef: LocatedString | undefined;
  let active = true;
  let parent: string | undefined;
  let mesh: string | undefined;
  let groups: LocatedString[] = [];
  let behaviours: ParsedBehaviourRef[] = [];
  let clips: ParsedClipRef[] = [];
  let animStates: LocatedString[] = [];
  const components: string[] = [];

  scanner.skipWhitespace();
  if (scanner.peek() !== '}') {
    while (true) {
      const key = scanner.readString();
      if (!key || !scanner.expectChar(':')) {
        return undefined;
      }
      const k = key.value;
      if (k === 'name') {
        nameRef = scanner.readString();
      } else if (k === 'active') {
        const raw = scanner.readPrimitiveRaw();
        active = raw !== 'false';
      } else if (k === 'parent') {
        scanner.skipWhitespace();
        if (scanner.peek() === '"') {
          parent = scanner.readString()?.value;
        } else {
          scanner.skipValue();
        }
      } else if (k === 'mesh') {
        scanner.skipWhitespace();
        if (scanner.peek() === '"') {
          mesh = scanner.readString()?.value;
        } else {
          scanner.skipValue();
        }
      } else if (k === 'groups') {
        groups = parseGroupsArray(scanner);
      } else if (k === 'behaviours') {
        behaviours = parseBehavioursArray(scanner);
      } else if (k === 'animationPlayer') {
        components.push('animationPlayer');
        clips = parseAnimationPlayer(scanner);
      } else if (k === 'animationTree') {
        components.push('animationTree');
        animStates = parseAnimationTree(scanner);
      } else {
        if (KNOWN_COMPONENT_KEYS.has(k)) {
          components.push(k);
        }
        if (!scanner.skipValue()) {
          return undefined;
        }
      }

      scanner.skipWhitespace();
      if (scanner.peek() === ',') {
        scanner.expectChar(',');
      } else {
        break;
      }
    }
  }

  if (!scanner.expectChar('}')) {
    return undefined;
  }
  if (!nameRef) {
    return undefined;
  }

  return {
    name: nameRef.value,
    nameLine: nameRef.line,
    nameCol: nameRef.col,
    active,
    parent,
    hierarchyPath: nameRef.value,
    mesh,
    groups,
    behaviours,
    clips,
    animStates,
    components,
  };
}

function computeHierarchyPaths(entities: ParsedEntity[]): void {
  const byName = new Map<string, ParsedEntity>();
  for (const entity of entities) {
    // Match ObjectHandle.Find semantics (last duplicate wins).
    byName.set(entity.name, entity);
  }

  for (const entity of entities) {
    const chain: string[] = [entity.name];
    const visited = new Set<string>([entity.name]);
    let currentParent = entity.parent;
    while (currentParent && !visited.has(currentParent)) {
      visited.add(currentParent);
      chain.push(currentParent);
      const parentEntity = byName.get(currentParent);
      currentParent = parentEntity?.parent;
    }
    chain.reverse();
    entity.hierarchyPath = chain.join(' / ');
  }
}

export function parseSceneAsset(filePath: string, content: string): ParsedScene {
  const text = content.charCodeAt(0) === 0xfeff ? content.slice(1) : content;
  const scanner = new JsonScanner(text);
  const entities: ParsedEntity[] = [];
  let guid: string | undefined;

  if (!scanner.expectChar('{')) {
    return {
      filePath,
      entities,
      parseError: 'Expected JSON object root',
    };
  }

  scanner.skipWhitespace();
  if (scanner.peek() !== '}') {
    while (true) {
      const key = scanner.readString();
      if (!key || !scanner.expectChar(':')) {
        return {
          filePath,
          guid,
          entities,
          parseError: `Malformed JSON near line ${scanner.getPosition().line + 1}`,
        };
      }
      if (key.value === 'guid') {
        scanner.skipWhitespace();
        if (scanner.peek() === '"') {
          guid = scanner.readString()?.value;
        } else {
          scanner.skipValue();
        }
      } else if (key.value === 'entities') {
        if (!scanner.expectChar('[')) {
          return {
            filePath,
            guid,
            entities,
            parseError: `Expected array for "entities" near line ${scanner.getPosition().line + 1}`,
          };
        }
        scanner.skipWhitespace();
        if (scanner.peek() !== ']') {
          while (true) {
            const entity = parseEntity(scanner);
            if (entity) {
              entities.push(entity);
            } else {
              scanner.skipWhitespace();
              if (scanner.peek() === ']' || scanner.peek() === undefined) {
                break;
              }
              return {
                filePath,
                guid,
                entities,
                parseError: `Malformed entity entry near line ${scanner.getPosition().line + 1}`,
              };
            }
            scanner.skipWhitespace();
            if (scanner.peek() === ',') {
              scanner.expectChar(',');
            } else {
              break;
            }
          }
        }
        scanner.expectChar(']');
      } else {
        if (!scanner.skipValue()) {
          return {
            filePath,
            guid,
            entities,
            parseError: `Malformed value for "${key.value}" near line ${scanner.getPosition().line + 1}`,
          };
        }
      }

      scanner.skipWhitespace();
      if (scanner.peek() === ',') {
        scanner.expectChar(',');
      } else {
        break;
      }
    }
  }

  if (!scanner.expectChar('}')) {
    return {
      filePath,
      guid,
      entities,
      parseError: `Expected closing brace near line ${scanner.getPosition().line + 1}`,
    };
  }

  computeHierarchyPaths(entities);
  return { filePath, guid, entities };
}
