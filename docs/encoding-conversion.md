# 项目源文件编码转换方法

## 背景

项目源文件混合了 GB2312 和 UTF-8 两种编码，导致部分中文注释在现代编辑器中显示为乱码。转换目标：将所有源文件统一为 UTF-8 编码，同时保持 `display_GB2312_string()` 使用的 GB2312 十六进制转义字符串不变。

## 转换原理

GB2312 编码的中文注释需要转换为 UTF-8，但以 `\x` 十六进制转义形式存在的 GB2312 字节序列（如 `"\xb5\xe7\xd1\xb9"` 表示"电压"）本身是纯 ASCII 字符，不受文件编码影响，**必须原样保留**。这些十六进制字符串直接传递给外部字库 ROM IC 用于计算字体地址，改变它们会导致 LCD 显示乱码。

## 转换方法

使用 Python 的 `codecs` 模块进行 GB2312 → UTF-8 转码：

```python
import os

root = r'F:\ARM\A2000TM4\EXP5_v3\EXP5_transmit_basic'

# 需要转换的文件列表
gb2312_files = [
    'JLX12864.c', 'JLX12864.h',
    'LM75BD.c', 'LM75BD.h',
    'PWM.c', 'PWM.h',
    'tm1638.c', 'tm1638.h',
]

for f in gb2312_files:
    path = os.path.join(root, f)

    # 1. 以二进制方式读取原始 GB2312 字节
    with open(path, 'rb') as fh:
        raw = fh.read()

    # 2. 按 GB2312 解码为 Unicode 字符串
    text = raw.decode('gb2312')

    # 3. 以 UTF-8 编码写回
    with open(path, 'w', encoding='utf-8') as fh:
        fh.write(text)
```

## 验证方法

### 1. 验证 UTF-8 有效性

```python
for f in all_files:
    with open(f, 'rb') as fh:
        raw = fh.read()
    text = raw.decode('utf-8')  # 不抛异常即为有效 UTF-8
    print(f'{f}: UTF-8 OK')
```

### 2. 验证 GB2312 十六进制字符串完整性

```python
import re

with open('uifunctionexp4_3.c', 'r', encoding='utf-8') as fh:
    content = fh.read()

# 所有 GB2312 十六进制转义字符串
gb2312_strings = [
    r'\xb5\xe7\xd1\xb9',      # 电压
    r'\xce\xc2\xb6\xc8',      # 温度
    r'\xa1\xe6',              # ℃
    r'\xc9\xe8\xd6\xc3',      # 设置
    r'\xd4\xd8\xc6\xb5',      # 载频
    r'\xc8\xa1\xcf\xfb',      # 取消
    r'\xc8\xb7\xb6\xa8',      # 确定
    r'\xd4\xd8\xc6\xb5\xb3\xac\xb7\xb6\xce\xa7',  # 载频超范围
    r'\xd4\xd8\xc6\xb5\xc9\xe8\xd6\xc3\xb3\xc9\xb9\xa6',  # 载频设置成功
]

for hex_str in gb2312_strings:
    assert hex_str in content, f'MISSING: {hex_str}'
print('All GB2312 strings preserved')
```

### 3. 验证 `display_GB2312_string` 函数逻辑完整

```python
checks = [
    'void display_GB2312_string',
    'text[i] - 0xb0',
    'text[i + 1] - 0xa1',
    'fontaddr * 32',
    'get_and_write_16x16',
    'get_and_write_8x16',
    '0x3cf80',
]
for check in checks:
    assert check in content, f'MISSING: {check}'
```

## 注意事项

1. **转换前备份**：建议先对原文件做 `.bak` 备份，转换验证无误后再删除
2. **混合编码项目**：如果项目已有部分文件是 UTF-8（如本项目的 `exp5.c`、`uifunctionexp4_3.c`），需先用 `decode('utf-8')` 和 `decode('gb2312')` 分别测试，确认编码后再决定是否转换
3. **`\x` 转义字符串天然安全**：C 语言的十六进制转义序列（`\xHH`）是纯 ASCII 字符 `\`、`x`、`0-9`、`a-f`，任何编码转换都不会影响它们
4. **不要转换第三方库**：`driverlib/`、`inc/`、`RTE/` 等目录是 TI TivaWare 库文件，不应修改
