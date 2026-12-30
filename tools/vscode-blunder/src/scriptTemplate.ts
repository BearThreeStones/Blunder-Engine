import * as fs from 'fs';
import * as path from 'path';

const CSHARP_KEYWORDS = new Set([
  'abstract', 'as', 'base', 'bool', 'break', 'byte', 'case', 'catch', 'char', 'checked',
  'class', 'const', 'continue', 'decimal', 'default', 'delegate', 'do', 'double', 'else',
  'enum', 'event', 'explicit', 'extern', 'false', 'finally', 'fixed', 'float', 'for',
  'foreach', 'goto', 'if', 'implicit', 'in', 'int', 'interface', 'internal', 'is', 'lock',
  'long', 'namespace', 'new', 'null', 'object', 'operator', 'out', 'override', 'params',
  'private', 'protected', 'public', 'readonly', 'ref', 'return', 'sbyte', 'sealed', 'short',
  'sizeof', 'stackalloc', 'static', 'string', 'struct', 'switch', 'this', 'throw', 'true',
  'try', 'typeof', 'uint', 'ulong', 'unchecked', 'unsafe', 'ushort', 'using', 'virtual',
  'void', 'volatile', 'while',
]);

export function validateCSharpIdentifier(name: string): string | undefined {
  const trimmed = name.trim();
  if (!trimmed) {
    return 'Script name cannot be empty.';
  }
  if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(trimmed)) {
    return 'Script name must be a valid C# identifier (letters, digits, underscore; cannot start with a digit).';
  }
  if (CSHARP_KEYWORDS.has(trimmed)) {
    return `'${trimmed}' is a reserved C# keyword.`;
  }
  return undefined;
}

export function generateBehaviourScriptSource(
  className: string,
  namespaceName: string
): string {
  const ns = namespaceName.trim() || 'GameScripts';
  return [
    'using Blunder;',
    '',
    `namespace ${ns};`,
    '',
    `public sealed class ${className} : Behaviour`,
    '{',
    '    public override void Ready()',
    '    {',
    '    }',
    '',
    '    public override void Tick(float deltaTime)',
    '    {',
    '    }',
    '}',
    '',
  ].join('\n');
}

export interface CreateBehaviourResult {
  filePath: string;
  content: string;
}

export function createBehaviourScriptFile(
  scriptsDir: string,
  className: string,
  namespaceName: string
): CreateBehaviourResult {
  const error = validateCSharpIdentifier(className);
  if (error) {
    throw new Error(error);
  }
  const cleanName = className.trim();
  const filePath = path.join(scriptsDir, `${cleanName}.cs`);
  if (fs.existsSync(filePath)) {
    throw new Error(`Script file already exists: ${filePath}`);
  }
  fs.mkdirSync(scriptsDir, { recursive: true });
  const content = generateBehaviourScriptSource(cleanName, namespaceName);
  fs.writeFileSync(filePath, content, 'utf8');
  return { filePath, content };
}
