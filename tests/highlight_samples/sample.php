<html><?php
# a comment
/** @var int $count */
namespace App\Models;
final class User extends Model {
    const LIMIT = 10;
    public function name(?string $given = null): string {
        $text = "Hello {$given} and $this->name\n" . 'it\'s';
        echo <<<EOT
Text with $given
EOT;
        return (string) ($given ?? self::LIMIT);
    }
}
?>
<p><?= $user ?></p></html>
