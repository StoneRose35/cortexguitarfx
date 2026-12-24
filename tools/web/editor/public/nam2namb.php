<?php
//declare(strict_types=1);

function field(object $object, string $key): mixed
{
    if (!property_exists($object, $key)) {
        throw new InvalidArgumentException("Missing field: $key");
    }
    return $object->$key;
}

function optional(object $object, string $key, mixed $default): mixed
{
    return property_exists($object, $key) ? $object->$key : $default;
}

function objectValue(mixed $value, string $name): object
{
    if (!is_object($value)) {
        throw new InvalidArgumentException("$name must be an object");
    }
    return $value;
}

function arrayValue(mixed $value, string $name): array
{
    if (!is_array($value)) {
        throw new InvalidArgumentException("$name must be an array");
    }
    return $value;
}

function stringValue(mixed $value, string $name): string
{
    if (!is_string($value)) {
        throw new InvalidArgumentException("$name must be a string");
    }
    return $value;
}

function numberValue(mixed $value, string $name): float
{
    if ((!is_int($value) && !is_float($value)) || !is_finite((float)$value)) {
        throw new InvalidArgumentException("$name must be a finite number");
    }
    return (float)$value;
}

function intValue(mixed $value, string $name): int
{
    return (int)numberValue($value, $name);
}

function boolValue(mixed $value, string $name): bool
{
    if (!is_bool($value)) {
        throw new InvalidArgumentException("$name must be a boolean");
    }
    return $value;
}

function activation(mixed $value): string
{
    $types = [
        'Tanh' => 0, 'Hardtanh' => 1, 'Fasttanh' => 2, 'ReLU' => 3,
        'LeakyReLU' => 4, 'PReLU' => 5, 'Sigmoid' => 6, 'SiLU' => 7,
        'Hardswish' => 8, 'LeakyHardtanh' => 9, 'LeakyHardTanh' => 9, 'Softsign' => 10,
    ];
    $config = is_object($value) ? $value : null;
    $name = stringValue($config === null ? $value : field($config, 'type'), 'activation type');
    if (!array_key_exists($name, $types)) {
        throw new InvalidArgumentException("Unknown activation type: $name");
    }
    $type = $types[$name];
    $params = [];
    if ($type === 9) {
        $params = [
            $config === null ? -1.0 : optional($config, 'min_val', -1.0),
            $config === null ? 1.0 : optional($config, 'max_val', 1.0),
            $config === null ? 0.01 : optional($config, 'min_slope', 0.01),
            $config === null ? 0.01 : optional($config, 'max_slope', 0.01),
        ];
    } elseif ($config !== null && $type === 4) {
        $params = [optional($config, 'negative_slope', 0.01)];
    } elseif ($config !== null && $type === 5) {
        if (property_exists($config, 'negative_slope')) {
            $params = [$config->negative_slope];
        } elseif (property_exists($config, 'negative_slopes')) {
            $params = arrayValue($config->negative_slopes, 'negative_slopes');
        }
    }
    if (count($params) > 255) {
        throw new InvalidArgumentException('Activation has too many parameters (max 255)');
    }
    $result = pack('CC', $type, count($params));
    foreach ($params as $param) {
        $result .= pack('g', numberValue($param, 'activation parameter'));
    }
    return $result;
}

function metadata(object $model): string
{
    $version = stringValue(field($model, 'version'), 'version');
    $parts = [0, 0, 0];
    if (preg_match('/^\s*([+-]?\d+)(?:\.([+-]?\d+)(?:\.([+-]?\d+))?)?/', $version, $matches)) {
        for ($i = 1; $i < count($matches); $i++) {
            $parts[$i - 1] = (int)$matches[$i];
        }
    }
    $flags = 0;
    $values = [0.0, 0.0, 0.0];
    if (isset($model->metadata)) {
        $meta = objectValue($model->metadata, 'metadata');
        foreach (['loudness', 'input_level_dbu', 'output_level_dbu'] as $i => $key) {
            if (isset($meta->$key)) {
                $flags |= 1 << $i;
                $values[$i] = numberValue($meta->$key, $key);
            }
        }
    }
    $sampleRate = property_exists($model, 'sample_rate') ? numberValue($model->sample_rate, 'sample_rate') : -1.0;
    return pack('CCCCeeee', $parts[0], $parts[1], $parts[2], $flags, $sampleRate, ...$values)
        . str_repeat("\0", 12);
}

function weights(object $model): array
{
    $all = [];
    if (field($model, 'architecture') === 'WaveNet') {
        $config = objectValue(field($model, 'config'), 'config');
        if (property_exists($config, 'condition_dsp')) {
            $all = weights(objectValue($config->condition_dsp, 'condition_dsp'));
        }
    }
    if (property_exists($model, 'weights')) {
        foreach (arrayValue($model->weights, 'weights') as $weight) {
            $all[] = numberValue($weight, 'weight');
        }
    }
    return $all;
}

function film(object $layer, string $key): string
{
    if (!property_exists($layer, $key) || $layer->$key === false) {
        return pack('CCv', 0, 0, 1);
    }
    $config = objectValue($layer->$key, $key);
    $active = boolValue(optional($config, 'active', true), 'active');
    $shift = boolValue(optional($config, 'shift', true), 'shift');
    return pack('CCv', ($active ? 1 : 0) | ($shift ? 2 : 0), 0, intValue(optional($config, 'groups', 1), 'groups'));
}

function gating(mixed $value): int
{
    $modes = ['none' => 0, 'gated' => 1, 'blended' => 2];
    $name = stringValue($value, 'gating_mode');
    if (!array_key_exists($name, $modes)) {
        throw new InvalidArgumentException("Invalid gating_mode: $name");
    }
    return $modes[$name];
}

function wavenet(object $config): string
{
    $layers = arrayValue(field($config, 'layers'), 'layers');
    $hasCondition = property_exists($config, 'condition_dsp');
    if (isset($config->head)) {
        error_log("Warning: WaveNet head config is not implemented in NeuralAmpModelerCore; the model will fail to load at runtime.");
    }
    $result = pack('CCCC', intValue(optional($config, 'in_channels', 1), 'in_channels'),
        isset($config->head) ? 1 : 0, count($layers), $hasCondition ? 1 : 0);
    if ($hasCondition) {
        $condition = objectValue($config->condition_dsp, 'condition_dsp');
        $result .= pack('V', count(weights($condition))) . metadata($condition) . modelBlock($condition);
    }
    foreach ($layers as $item) {
        $layer = objectValue($item, 'layer');
        $channels = intValue(field($layer, 'channels'), 'channels');
        $dilations = arrayValue(field($layer, 'dilations'), 'dilations');
        $count = count($dilations);
        if (isset($layer->kernel_sizes) && is_array($layer->kernel_sizes)) {
            $kernels = $layer->kernel_sizes;
        } elseif (property_exists($layer, 'kernel_size')) {
            $kernels = array_fill(0, $count, $layer->kernel_size);
        } else {
            throw new InvalidArgumentException('Layer array missing kernel_size or kernel_sizes');
        }
        if (count($kernels) !== $count) {
            throw new InvalidArgumentException('kernel_sizes length does not match dilations length');
        }
        if (isset($layer->head)) {
            $head = objectValue($layer->head, 'head');
            $headSize = intValue(field($head, 'out_channels'), 'out_channels');
            $headKernel = intValue(field($head, 'kernel_size'), 'kernel_size');
            $headBias = boolValue(field($head, 'bias'), 'bias');
        } elseif (property_exists($layer, 'head_size')) {
            $headSize = intValue($layer->head_size, 'head_size');
            $headKernel = 1;
            $headBias = boolValue(field($layer, 'head_bias'), 'head_bias');
        } else {
            throw new InvalidArgumentException('Layer array missing head configuration');
        }
        $result .= pack('vvvvvvCCvv',
            intValue(field($layer, 'input_size'), 'input_size'),
            intValue(field($layer, 'condition_size'), 'condition_size'),
            $headSize, $channels, intValue(optional($layer, 'bottleneck', $channels), 'bottleneck'),
            $headKernel, $headBias ? 1 : 0, $count,
            intValue(optional($layer, 'groups_input', 1), 'groups_input'),
            intValue(optional($layer, 'groups_input_mixin', 1), 'groups_input_mixin'));
        $layer1 = property_exists($layer, 'layer1x1') ? objectValue($layer->layer1x1, 'layer1x1') : null;
        $head1 = property_exists($layer, 'head1x1') ? objectValue($layer->head1x1, 'head1x1') : null;
        $result .= pack('CvC', $layer1 === null || boolValue(field($layer1, 'active'), 'active') ? 1 : 0,
            $layer1 === null ? 1 : intValue(field($layer1, 'groups'), 'groups'), 0);
        $result .= pack('CvvC', $head1 !== null && boolValue(field($head1, 'active'), 'active') ? 1 : 0,
            $head1 === null ? $channels : intValue(field($head1, 'out_channels'), 'out_channels'),
            $head1 === null ? 1 : intValue(field($head1, 'groups'), 'groups'), 0);
        foreach (['conv_pre_film', 'conv_post_film', 'input_mixin_pre_film', 'input_mixin_post_film',
                  'activation_pre_film', 'activation_post_film', 'layer1x1_post_film', 'head1x1_post_film'] as $key) {
            $result .= film($layer, $key);
        }
        foreach ($dilations as $dilation) {
            $result .= pack('V', intValue($dilation, 'dilation'));
        }
        foreach ($kernels as $kernel) {
            $result .= pack('v', intValue($kernel, 'kernel size'));
        }
        $activations = field($layer, 'activation');
        $activations = is_array($activations) ? $activations : array_fill(0, $count, $activations);
        if (count($activations) !== $count) {
            throw new InvalidArgumentException('activation length does not match dilations length');
        }
        foreach ($activations as $itemActivation) {
            $result .= activation($itemActivation);
        }
        if (property_exists($layer, 'gating_mode')) {
            $modes = is_array($layer->gating_mode) ? $layer->gating_mode : array_fill(0, $count, $layer->gating_mode);
            if (count($modes) !== $count) {
                throw new InvalidArgumentException('gating_mode length does not match dilations length');
            }
            $modes = array_map('gating', $modes);
        } else {
            $mode = property_exists($layer, 'gated') && boolValue($layer->gated, 'gated') ? 1 : 0;
            $modes = array_fill(0, $count, $mode);
        }
        foreach ($modes as $mode) {
            $result .= pack('C', $mode);
        }
        $secondary = optional($layer, 'secondary_activation', 'Sigmoid');
        if (is_array($secondary) && count($secondary) !== $count) {
            throw new InvalidArgumentException('secondary_activation length does not match dilations length');
        }
        foreach ($modes as $i => $mode) {
            $result .= $mode === 0 ? pack('CC', 0, 0)
                : activation(is_array($secondary) ? $secondary[$i] : $secondary);
        }
    }
    return $result;
}

function modelBlock(object $model): string
{
    $arch = stringValue(field($model, 'architecture'), 'architecture');
    $config = objectValue(field($model, 'config'), 'config');
    switch ($arch) {
        case 'Linear':
            $id = 0;
            $data = pack('VCCCC', intValue(field($config, 'receptive_field'), 'receptive_field'),
                boolValue(field($config, 'bias'), 'bias') ? 1 : 0,
                intValue(optional($config, 'in_channels', 1), 'in_channels'),
                intValue(optional($config, 'out_channels', 1), 'out_channels'), 0);
            break;
        case 'ConvNet':
            $id = 1;
            $dilations = arrayValue(field($config, 'dilations'), 'dilations');
            $data = pack('vCCvCC', intValue(field($config, 'channels'), 'channels'),
                boolValue(field($config, 'batchnorm'), 'batchnorm') ? 1 : 0, count($dilations),
                intValue(optional($config, 'groups', 1), 'groups'), intValue(optional($config, 'in_channels', 1), 'in_channels'),
                intValue(optional($config, 'out_channels', 1), 'out_channels'));
            $data .= activation(field($config, 'activation'));
            foreach ($dilations as $dilation) {
                $data .= pack('V', intValue($dilation, 'dilation'));
            }
            break;
        case 'LSTM':
            $id = 2;
            $data = pack('vvvCCv', intValue(field($config, 'num_layers'), 'num_layers'),
                intValue(field($config, 'input_size'), 'input_size'),
                intValue(field($config, 'hidden_size'), 'hidden_size'),
                intValue(optional($config, 'in_channels', 1), 'in_channels'),
                intValue(optional($config, 'out_channels', 1), 'out_channels'), 0);
            break;
        case 'WaveNet':
            $id = 3;
            $data = wavenet($config);
            break;
        default:
            throw new InvalidArgumentException("Unknown architecture: $arch");
    }
    if (strlen($data) > 65535) {
        throw new InvalidArgumentException('Config too large for uint16');
    }
    return pack('CCv', $id, 0, strlen($data)) . $data;
}

function convert(object $model): string
{
    $block = modelBlock($model);
    $weightValues = weights($model);
    $offset = 80 + strlen($block);
    $padding = (4 - $offset % 4) % 4;
    $offset += $padding;
    $header = pack('VvvVVVVVV', 0x4e414d42, 1, 0, $offset + count($weightValues) * 4,
        $offset, count($weightValues), strlen($block), 0, 0);
    $binary = $header . metadata($model) . $block . str_repeat("\0", $padding);
    foreach ($weightValues as $weight) {
        $binary .= pack('g', $weight);
    }
    $checksum = crc32(substr($binary, 0, 24) . substr($binary, 28));
    return substr_replace($binary, pack('V', $checksum), 24, 4);
}

function resolveContainer(object $model, ?float $shrink): object
{
    if (field($model, 'architecture') !== 'SlimmableContainer') {
        return $model;
    }
    if ($shrink === null) {
        throw new InvalidArgumentException('Error: input is a SlimmableContainer; use shrink=<shrinkFactor> request parameter to select a submodel');
    }
    $config = objectValue(field($model, 'config'), 'config');
    $submodels = arrayValue(field($config, 'submodels'), 'submodels');
    if (count($submodels) === 0) {
        throw new InvalidArgumentException('SlimmableContainer submodels must not be empty');
    }
    $selected = null;
    foreach ($submodels as $submodel) {
        $selected = objectValue($submodel, 'submodel');
        if ($shrink < numberValue(field($selected, 'max_value'), 'max_value')) {
            break;
        }
    }
    $selected = clone objectValue(field($selected, 'model'), 'model');
    foreach (['version', 'metadata', 'sample_rate'] as $key) {
        if (property_exists($model, $key) && !property_exists($selected, $key)) {
            $selected->$key = $model->$key;
        }
    }
    return $selected;
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
    header('Allow: POST');
    http_response_code(405);
    header('Content-Type: text/html; charset=utf-8');
    exit("<html><head><title>Nam2Nam Converter</title></head><body>Call using POST with the shrink parameter as an request parameter, e.g. nam2namb.php?shrink=0.25</body></html>\n");
}

try {
    $shrink = null;
    if (array_key_exists('shrink', $_GET)) {
        $value = $_GET['shrink'];
        if (!is_string($value) || !is_numeric($value) || !is_finite((float)$value)
            || (float)$value < 0 || (float)$value > 1) {
            throw new InvalidArgumentException('shrink must be a number between 0 and 1');
        }
        $shrink = (float)$value;
    }
    $body = file_get_contents('php://input');
    if ($body === false) {
        throw new RuntimeException('Unable to read request body');
    }
    $model = objectValue(json_decode($body, false, 512, JSON_THROW_ON_ERROR), 'model');
    $binary = convert(resolveContainer($model, $shrink));
    header('Content-Type: application/octet-stream');
    header('Content-Length: ' . strlen($binary));
    echo $binary;
} catch (JsonException | InvalidArgumentException $error) {
    http_response_code(400);
    header('Content-Type: text/plain; charset=utf-8');
    echo 'Error: ' . $error->getMessage() . "\n";
} catch (RuntimeException $error) {
    error_log($error->getMessage());
    http_response_code(501);
    header('Content-Type: text/plain; charset=utf-8');
    echo 'Error reading request body, Error: ' . $error . '\n';
} catch (Exception $error)
{
    error_log($error);
    http_response_code(502);
    header('Content-Type: text/plain; charset=utf-8');
    echo 'General Error: ' . $error . '\n';
}
