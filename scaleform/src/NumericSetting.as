package
{
    // The vanilla slider uses integer positions. Float coordinates arrive scaled
    // from native code so decimal increments never accumulate binary rounding.
    public final class NumericSetting
    {
        private static const INT64_MIN:String = "-9223372036854775808";
        private static const INT64_MAX:String = "9223372036854775807";

        public static function hasBound(value:*):Boolean
        {
            return value !== undefined && value !== null && value !== "";
        }
        public static function isNumeric(row:Object):Boolean
        {
            return row != null && (row.type == "int" || row.type == "float");
        }
        public static function isSlider(row:Object):Boolean
        {
            if (!isNumeric(row) || !row.editable) return false;
            if (row.slider !== undefined) return Boolean(row.slider);
            if (row.type == "float") return Boolean(row.sliderScale);
            return hasBound(row.minimum) && hasBound(row.maximum);
        }
        public static function isTextNumeric(row:Object):Boolean
        {
            return isNumeric(row) && Boolean(row.editable) && !isSlider(row);
        }
        public static function steps(row:Object):Number
        {
            return row.type == "float" ? Number(row.sliderSteps) : Number(row.maximum) - Number(row.minimum);
        }
        public static function position(row:Object):Number
        {
            if (row.type == "int") return Number(row.value) - Number(row.minimum);
            if (Number(row.value) >= Number(row.sliderMaximum) / Number(row.sliderScale)) return steps(row);
            var position:Number = (Number(row.value) * Number(row.sliderScale) - Number(row.sliderMinimum)) / Number(row.sliderStep);
            position = Math.max(0, Math.min(steps(row), Math.round(position)));
            // Near Number's precision limit, multiplying a saved decimal back by
            // its scale can move the estimate. Recover its exact neighboring tick.
            if (atPosition(row, position) != row.value) {
                if (position > 0 && atPosition(row, position - 1) == row.value) return position - 1;
                if (position < steps(row) && atPosition(row, position + 1) == row.value) return position + 1;
            }
            return position;
        }
        public static function atPosition(row:Object, position:Number):*
        {
            position = Math.max(0, Math.min(steps(row), Math.round(position)));
            if (row.type == "int") return String(Number(row.minimum) + position);
            var value:Number = position == steps(row) ? Number(row.sliderMaximum) :
                Number(row.sliderMinimum) + position * Number(row.sliderStep);
            return value / Number(row.sliderScale);
        }
        private static function boundText(row:Object, isMin:Boolean):String
        {
            var raw:* = isMin ? row.minimum : row.maximum;
            if (!hasBound(raw)) return "";
            if (row.type == "int") return String(raw);
            if (row.sliderScale) return text(row, Number(isMin ? row.sliderMinimum : row.sliderMaximum) / Number(row.sliderScale));
            return text(row, Number(raw));
        }
        // Inclusive bounds for the detail column, or "" when the schema set none.
        public static function range(row:Object):String
        {
            if (!isNumeric(row)) return "";
            var low:String = boundText(row, true), high:String = boundText(row, false);
            if (low && high) return low + " - " + high;
            if (low) return ">= " + low;
            if (high) return "<= " + high;
            return "";
        }
        public static function inputText(row:Object):String
        {
            return row.type == "int" ? String(row.value) : text(row, row.value);
        }
        public static function inputHint(row:Object):String
        {
            var bounds:String = range(row);
            return bounds ? tr("numbers.rangeHint", {range:bounds}) : tr("numbers.enterHint");
        }
        private static function rangeError(row:Object):String
        {
            var low:String = boundText(row, true), high:String = boundText(row, false);
            if (low && high) return tr("numbers.between", {min:low, max:high});
            if (low) return tr("numbers.atLeast", {min:low});
            if (high) return tr("numbers.atMost", {max:high});
            return tr("numbers.outOfRange");
        }
        private static function isAsciiSpace(code:uint):Boolean
        {
            return code == 32 || code == 9 || code == 10 || code == 13;
        }
        private static function isDigit(code:uint):Boolean
        {
            return code >= 48 && code <= 57;
        }
        private static function trimAscii(value:String):String
        {
            var start:int = 0, end:int = value.length;
            while (start < end && isAsciiSpace(value.charCodeAt(start))) ++start;
            while (end > start && isAsciiSpace(value.charCodeAt(end - 1))) --end;
            return start == 0 && end == value.length ? value : value.substring(start, end);
        }
        private static function canonicalInt(value:String):String
        {
            var negative:Boolean = value.charAt(0) == "-";
            var index:int = negative || value.charAt(0) == "+" ? 1 : 0;
            while (index < value.length && value.charCodeAt(index) == 48) ++index;
            if (index >= value.length) return "0";
            return (negative ? "-" : "") + value.substr(index);
        }
        private static function isIntSyntax(value:String):Boolean
        {
            var length:int = value.length;
            if (!length) return false;
            var i:int = value.charCodeAt(0) == 43 || value.charCodeAt(0) == 45 ? 1 : 0;
            if (i >= length) return false;
            for (; i < length; ++i) if (!isDigit(value.charCodeAt(i))) return false;
            return true;
        }
        private static function isFloatSyntax(value:String):Boolean
        {
            var length:int = value.length;
            if (!length) return false;
            var i:int = value.charCodeAt(0) == 43 || value.charCodeAt(0) == 45 ? 1 : 0;
            var digits:Boolean = false;
            while (i < length && isDigit(value.charCodeAt(i))) { digits = true; ++i; }
            if (i < length && value.charCodeAt(i) == 46) {
                ++i;
                while (i < length && isDigit(value.charCodeAt(i))) { digits = true; ++i; }
            }
            if (!digits) return false;
            if (i < length && (value.charCodeAt(i) == 101 || value.charCodeAt(i) == 69)) {
                ++i;
                if (i < length && (value.charCodeAt(i) == 43 || value.charCodeAt(i) == 45)) ++i;
                var expDigits:Boolean = false;
                while (i < length && isDigit(value.charCodeAt(i))) { expDigits = true; ++i; }
                if (!expDigits) return false;
            }
            return i == length;
        }
        private static function compareInt(a:String, b:String):int
        {
            var negA:Boolean = a.charAt(0) == "-", negB:Boolean = b.charAt(0) == "-";
            if (negA != negB) return negA ? -1 : 1;
            var da:String = negA ? a.substr(1) : a, db:String = negB ? b.substr(1) : b;
            var cmp:int = da.length != db.length ? (da.length < db.length ? -1 : 1) : (da < db ? -1 : da > db ? 1 : 0);
            return negA ? -cmp : cmp;
        }
        // Validate and normalize typed numeric input against full int64 / finite double bounds.
        public static function parse(row:Object, raw:String):Object
        {
            var trimmed:String = trimAscii(raw == null ? "" : String(raw));
            if (row.type == "int") {
                if (!isIntSyntax(trimmed)) return {ok:false, error:tr("numbers.invalidInt")};
                var integer:String = canonicalInt(trimmed);
                if (compareInt(integer, INT64_MIN) < 0 || compareInt(integer, INT64_MAX) > 0)
                    return {ok:false, error:rangeError(row)};
                if (hasBound(row.minimum) && compareInt(integer, canonicalInt(String(row.minimum))) < 0)
                    return {ok:false, error:rangeError(row)};
                if (hasBound(row.maximum) && compareInt(integer, canonicalInt(String(row.maximum))) > 0)
                    return {ok:false, error:rangeError(row)};
                return {ok:true, value:integer, error:""};
            }
            if (!isFloatSyntax(trimmed))
                return {ok:false, error:tr("numbers.invalidFloat")};
            var number:Number = Number(trimmed);
            if (!isFinite(number)) return {ok:false, error:rangeError(row)};
            if (number == 0) number = 0;
            if (hasBound(row.minimum) && number < Number(row.minimum))
                return {ok:false, error:rangeError(row)};
            if (hasBound(row.maximum) && number > Number(row.maximum))
                return {ok:false, error:rangeError(row)};
            return {ok:true, value:number, error:""};
        }
        public static function text(row:Object, value:*):String
        {
            if (row.type == "bool") return value ? tr("values.on") : tr("values.off");
            if (row.type == "key") {
                if (Number(value) == 255) return tr("values.unbound");
                if (row.gamepad) return ControllerButtons.keyName(uint(value));
                if (value == row.value && row.valueName) return String(row.valueName);
                if (value == row.defaultValue && row.defaultName) return String(row.defaultName);
                return tr("keys.hex", {code:uint(value).toString(16).toUpperCase()});
            }
            if (row.type == "float" && row.decimals >= 0) {
                var fixed:String = Number(value).toFixed(int(row.decimals));
                // Preserve an off-step saved value or default in the display.
                if (Number(fixed) == Number(value)) return fixed;
            }
            return String(value);
        }
    }
}
