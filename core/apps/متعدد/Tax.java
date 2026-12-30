// Java: الضريبة بحساب عشري دقيق
import java.math.*;

public class Tax {
    public static class Invoice {
        public final String customer;
        public Invoice(String customer) { this.customer = customer; }
        public String label(int number) { return "فاتورة " + number + " - " + customer; }
    }
    public static BigDecimal vat(BigDecimal amount, int percent) {
        if (percent < 0 || percent > 100) throw new IllegalArgumentException("نسبة غير صالحة");
        return amount.multiply(BigDecimal.valueOf(percent)).divide(BigDecimal.valueOf(100), 2, RoundingMode.HALF_EVEN);
    }
    public static Invoice invoice(String customer) { return new Invoice(customer); }
    public static Object echo(Object v) { return v; }
}
